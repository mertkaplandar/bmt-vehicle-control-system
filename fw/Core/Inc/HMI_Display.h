#ifndef INC_HMI_DISPLAY_H_
#define INC_HMI_DISPLAY_H_

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

#ifndef HMI_TX_PERIOD_MS
#define HMI_TX_PERIOD_MS 500U /* Saniyede 2 kez gonderim */
#endif

#ifndef HMI_TX_HEADER_CHAR
#define HMI_TX_HEADER_CHAR '<'
#endif

#ifndef HMI_TX_FOOTER_CHAR
#define HMI_TX_FOOTER_CHAR '>'
#endif

#ifndef HMI_RX_HEADER_CHAR
#define HMI_RX_HEADER_CHAR '$'
#endif

#ifndef HMI_RX_FOOTER_CHAR
#define HMI_RX_FOOTER_CHAR '>'
#endif

typedef struct
{
    char tx_header;
    char tx_footer;
    char rx_header;
    char rx_footer;
} HMI_FrameConfig_t;

typedef struct
{
    float speed;
    float battery_voltage;
    float battery_current;
    float battery_temperature;
    float charge_power;
    float insulation_res;
    char  gear; /* 'P', 'R', 'N', 'D' vb. */
} HMI_TxData_t;

typedef struct
{
    uint8_t  battery_pct;  /* 0 - 100 */
    uint8_t  hydrogen_pct; /* 0 - 100 */
    uint32_t last_rx_tick; /* HAL_GetTick() zamani */
    bool     valid;        /* En az bir gecerli paket alindi mi */
} HMI_RxData_t;

typedef struct
{
    uint32_t tx_packets;
    uint32_t tx_dropped;
    uint32_t rx_packets;
    uint32_t rx_parse_errors;
} HMI_Stats_t;

typedef void (*HMI_RxCallback_t)(const HMI_RxData_t *rx_data, void *ctx);

/* Baslatma ve callback kaydi */
bool HMI_Display_Init(UART_HandleTypeDef *huart);
void HMI_Display_SetRxCallback(HMI_RxCallback_t cb, void *ctx);
void HMI_Display_SetFrameConfig(const HMI_FrameConfig_t *cfg);

/* Veri guncelleme ve okuma */
void HMI_Display_SetTxData(const HMI_TxData_t *data);
bool HMI_Display_GetRxData(HMI_RxData_t *out_data);

/* Ana dongu (non-blocking) ve anlik gonderim */
void HMI_Display_Process(void);
bool HMI_Display_SendNow(void);
void HMI_Display_GetStats(HMI_Stats_t *out_stats);

/* Kesme ve HAL callback baglantilari */
void HMI_Display_IRQHandler(void);
void HMI_Display_TxCpltCallback(UART_HandleTypeDef *huart);
void HMI_Display_ErrorCallback(UART_HandleTypeDef *huart);

#endif /* INC_HMI_DISPLAY_H_ */
