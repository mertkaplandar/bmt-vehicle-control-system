#include "HMI_Display.h"
#include "../../Drivers/User_Drivers/Inc/UART_Driver.h"

#include <stdio.h>
#include <string.h>

#define HMI_RX_LINE_MAX     32U
#define HMI_RX_CHUNK_SIZE   64U
#define HMI_FLOAT_MAX_ABS   9999999.0f

typedef enum
{
    HMI_PARSE_WAIT_START = 0,
    HMI_PARSE_COLLECT
} hmi_parse_state_t;

static UartRaw_Handle_t s_uart;
static bool s_initialized = false;

static HMI_TxData_t s_tx_data = {
    .gear = 'N'
};
static HMI_RxData_t s_rx_data = {0};
static HMI_Stats_t  s_stats   = {0};

static HMI_RxCallback_t s_rx_cb  = NULL;
static void            *s_rx_ctx = NULL;

static HMI_FrameConfig_t s_frame_cfg = {
    .tx_header = HMI_TX_HEADER_CHAR,
    .tx_footer = HMI_TX_FOOTER_CHAR,
    .rx_header = HMI_RX_HEADER_CHAR,
    .rx_footer = HMI_RX_FOOTER_CHAR
};

static uint32_t s_last_tx_tick = 0U;

static hmi_parse_state_t s_parse_state = HMI_PARSE_WAIT_START;
static char              s_rx_line[HMI_RX_LINE_MAX];
static uint8_t           s_rx_idx = 0U;

/* ---------------- Dahili Yardimcilar ---------------- */

static bool prv_AppendChar(char *buf, size_t buf_size, size_t *pos, char c)
{
    if ((*pos + 1U) >= buf_size)
    {
        return false;
    }
    buf[(*pos)++] = c;
    buf[*pos] = '\0';
    return true;
}

/* newlib-nano _printf_float bagimliligi olmadan 2 ondalik basamak formatlar */
static bool prv_AppendFixed2(char *buf, size_t buf_size, size_t *pos, float val)
{
    if (!(val == val)) /* NaN kontrolu */
    {
        val = 0.0f;
    }

    if (val < 0.0f)
    {
        if (!prv_AppendChar(buf, buf_size, pos, '-'))
        {
            return false;
        }
        val = -val;
    }

    if (val > HMI_FLOAT_MAX_ABS)
    {
        val = HMI_FLOAT_MAX_ABS;
    }

    uint32_t scaled = (uint32_t)(val * 100.0f + 0.5f);
    uint32_t whole  = scaled / 100U;
    uint32_t frac   = scaled % 100U;

    int written = snprintf(&buf[*pos], buf_size - *pos, "%lu.%02lu",
                           (unsigned long)whole, (unsigned long)frac);
    if (written < 0 || (size_t)written >= (buf_size - *pos))
    {
        return false;
    }

    *pos += (size_t)written;
    return true;
}

static bool prv_ParsePctToken(const char *s, size_t len, uint8_t *out)
{
    if (len == 0U || len > 3U)
    {
        return false;
    }

    uint16_t val = 0U;
    for (size_t i = 0U; i < len; i++)
    {
        if (s[i] < '0' || s[i] > '9')
        {
            return false;
        }
        val = (uint16_t)(val * 10U + (uint16_t)(s[i] - '0'));
    }

    if (val > 100U)
    {
        return false;
    }

    *out = (uint8_t)val;
    return true;
}

static void prv_HandleRxLine(const char *line, uint8_t len)
{
    const char *comma = memchr(line, ',', len);
    if (comma == NULL)
    {
        s_stats.rx_parse_errors++;
        return;
    }

    size_t first_len  = (size_t)(comma - line);
    size_t second_len = (size_t)len - first_len - 1U;

    /* Ikinci virgul varsa gecersiz paket */
    if (memchr(comma + 1, ',', second_len) != NULL)
    {
        s_stats.rx_parse_errors++;
        return;
    }

    uint8_t bat_pct = 0U;
    uint8_t h2_pct  = 0U;

    if (!prv_ParsePctToken(line, first_len, &bat_pct) ||
        !prv_ParsePctToken(comma + 1, second_len, &h2_pct))
    {
        s_stats.rx_parse_errors++;
        return;
    }

    s_rx_data.battery_pct  = bat_pct;
    s_rx_data.hydrogen_pct = h2_pct;
    s_rx_data.last_rx_tick = HAL_GetTick();
    s_rx_data.valid        = true;
    s_stats.rx_packets++;

    if (s_rx_cb != NULL)
    {
        s_rx_cb(&s_rx_data, s_rx_ctx);
    }
}

static void prv_ProcessRxBytes(void)
{
    uint8_t chunk[HMI_RX_CHUNK_SIZE];
    uint16_t n = UartRaw_Read(&s_uart, chunk, sizeof(chunk));

    for (uint16_t i = 0U; i < n; i++)
    {
        uint8_t b = chunk[i];

        if (b == (uint8_t)s_frame_cfg.rx_header)
        {
            s_rx_idx      = 0U;
            s_parse_state = HMI_PARSE_COLLECT;
            continue;
        }

        if (s_parse_state == HMI_PARSE_COLLECT)
        {
            if (b == (uint8_t)s_frame_cfg.rx_footer)
            {
                s_rx_line[s_rx_idx] = '\0';
                prv_HandleRxLine(s_rx_line, s_rx_idx);
                s_rx_idx      = 0U;
                s_parse_state = HMI_PARSE_WAIT_START;
            }
            else if (s_rx_idx >= (HMI_RX_LINE_MAX - 1U))
            {
                s_stats.rx_parse_errors++;
                s_rx_idx      = 0U;
                s_parse_state = HMI_PARSE_WAIT_START;
            }
            else
            {
                s_rx_line[s_rx_idx++] = (char)b;
            }
        }
    }
}

/* ---------------- Genel Fonksiyonlar ---------------- */

bool HMI_Display_Init(UART_HandleTypeDef *huart)
{
    if (huart == NULL)
    {
        return false;
    }

    memset(&s_rx_data, 0, sizeof(s_rx_data));
    memset(&s_stats, 0, sizeof(s_stats));
    s_parse_state  = HMI_PARSE_WAIT_START;
    s_rx_idx       = 0U;
    s_last_tx_tick = HAL_GetTick();

    if (s_tx_data.gear == '\0')
    {
        s_tx_data.gear = 'N';
    }

    s_initialized = UartRaw_Init(&s_uart, huart);
    return s_initialized;
}

void HMI_Display_SetRxCallback(HMI_RxCallback_t cb, void *ctx)
{
    s_rx_cb  = cb;
    s_rx_ctx = ctx;
}

void HMI_Display_SetFrameConfig(const HMI_FrameConfig_t *cfg)
{
    if (cfg == NULL)
    {
        return;
    }

    if (cfg->tx_header != '\0')
    {
        s_frame_cfg.tx_header = cfg->tx_header;
    }
    if (cfg->tx_footer != '\0')
    {
        s_frame_cfg.tx_footer = cfg->tx_footer;
    }
    if (cfg->rx_header != '\0')
    {
        s_frame_cfg.rx_header = cfg->rx_header;
    }
    if (cfg->rx_footer != '\0')
    {
        s_frame_cfg.rx_footer = cfg->rx_footer;
    }
}

void HMI_Display_SetTxData(const HMI_TxData_t *data)
{
    if (data == NULL)
    {
        return;
    }

    s_tx_data = *data;
    if (s_tx_data.gear == '\0')
    {
        s_tx_data.gear = 'N';
    }
}

bool HMI_Display_GetRxData(HMI_RxData_t *out_data)
{
    if (out_data == NULL || !s_rx_data.valid)
    {
        return false;
    }

    *out_data = s_rx_data;
    return true;
}

bool HMI_Display_SendNow(void)
{
    if (!s_initialized)
    {
        return false;
    }

    char frame[UART_RAW_TX_MAX_CHUNK];
    size_t pos = 0U;

    const float fields[6] = {
        s_tx_data.speed,
        s_tx_data.battery_voltage,
        s_tx_data.battery_current,
        s_tx_data.battery_temperature,
        s_tx_data.charge_power,
        s_tx_data.insulation_res
    };

    if (!prv_AppendChar(frame, sizeof(frame), &pos, s_frame_cfg.tx_header))
    {
        s_stats.tx_dropped++;
        return false;
    }

    for (size_t i = 0U; i < 6U; i++)
    {
        if (!prv_AppendFixed2(frame, sizeof(frame), &pos, fields[i]) ||
            !prv_AppendChar(frame, sizeof(frame), &pos, ','))
        {
            s_stats.tx_dropped++;
            return false;
        }
    }

    char gear = (s_tx_data.gear != '\0') ? s_tx_data.gear : 'N';
    if (!prv_AppendChar(frame, sizeof(frame), &pos, gear) ||
        !prv_AppendChar(frame, sizeof(frame), &pos, s_frame_cfg.tx_footer))
    {
        s_stats.tx_dropped++;
        return false;
    }

    if (!UartRaw_Send(&s_uart, (const uint8_t *)frame, (uint16_t)pos))
    {
        s_stats.tx_dropped++;
        return false;
    }

    s_stats.tx_packets++;
    return true;
}

void HMI_Display_Process(void)
{
    if (!s_initialized)
    {
        return;
    }

    UartRaw_Process(&s_uart);
    prv_ProcessRxBytes();

    uint32_t now = HAL_GetTick();
    if ((now - s_last_tx_tick) >= HMI_TX_PERIOD_MS)
    {
        s_last_tx_tick = now;
        (void)HMI_Display_SendNow();
    }
}

void HMI_Display_GetStats(HMI_Stats_t *out_stats)
{
    if (out_stats != NULL)
    {
        *out_stats = s_stats;
    }
}

/* ---------------- Kesme ve HAL Callback Kancalari ---------------- */

void HMI_Display_IRQHandler(void)
{
    if (s_initialized)
    {
        UartRaw_IRQHandler(&s_uart);
    }
}

void HMI_Display_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (s_initialized)
    {
        UartRaw_TxCpltCallback(&s_uart, huart);
    }
}

void HMI_Display_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (s_initialized)
    {
        UartRaw_ErrorCallback(&s_uart, huart);
    }
}
