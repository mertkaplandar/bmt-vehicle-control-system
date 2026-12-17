#include "../../User_Drivers/Inc/UART_Driver.h"

#include <string.h>

/* ---------------- Dahili Yardımcılar ---------------- */

static uint32_t prv_EnterCritical(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static void prv_ExitCritical(uint32_t primask)
{
    if (primask == 0U)
    {
        __enable_irq();
    }
}

static void prv_SwRxPushByte(UartRaw_Handle_t *drv, uint8_t b)
{
    uint16_t next = (uint16_t)((drv->sw_rx_head + 1U) % UART_RAW_SW_RX_SIZE);
    if (next == drv->sw_rx_tail)
    {
        /* RX yazılım buffer'ı doldu: kilitlenme/taşma kurtarması iste */
        drv->stats.rx_sw_overflows++;
        drv->need_recover = true;
        return;
    }
    drv->sw_rx_buf[drv->sw_rx_head] = b;
    drv->sw_rx_head = next;
    drv->stats.rx_bytes_total++;
}

static void prv_PullDmaToSwRx(UartRaw_Handle_t *drv)
{
    if (drv->huart == NULL || drv->huart->hdmarx == NULL)
    {
        return;
    }

    uint16_t ndtr = (uint16_t)__HAL_DMA_GET_COUNTER(drv->huart->hdmarx);
    uint16_t curr_idx = (uint16_t)(UART_RAW_DMA_RX_SIZE - ndtr);
    if (curr_idx >= UART_RAW_DMA_RX_SIZE)
    {
        curr_idx = 0U;
    }

    while (drv->dma_last_idx != curr_idx)
    {
        prv_SwRxPushByte(drv, drv->dma_rx_buf[drv->dma_last_idx]);
        drv->dma_last_idx = (uint16_t)((drv->dma_last_idx + 1U) % UART_RAW_DMA_RX_SIZE);
        if (drv->need_recover)
        {
            break;
        }
    }
}

static bool prv_StartRxDma(UartRaw_Handle_t *drv)
{
    drv->dma_last_idx = 0U;
    memset(drv->dma_rx_buf, 0, sizeof(drv->dma_rx_buf));

    __HAL_UART_CLEAR_OREFLAG(drv->huart);
    __HAL_UART_CLEAR_FEFLAG(drv->huart);
    __HAL_UART_CLEAR_NEFLAG(drv->huart);
    __HAL_UART_CLEAR_PEFLAG(drv->huart);
    __HAL_UART_CLEAR_IDLEFLAG(drv->huart);

    if (HAL_UART_Receive_DMA(drv->huart, drv->dma_rx_buf, UART_RAW_DMA_RX_SIZE) != HAL_OK)
    {
        return false;
    }

    __HAL_UART_ENABLE_IT(drv->huart, UART_IT_IDLE);
    return true;
}

static bool prv_StartRxIt(UartRaw_Handle_t *drv)
{
    __HAL_UART_CLEAR_OREFLAG(drv->huart);
    __HAL_UART_CLEAR_FEFLAG(drv->huart);
    __HAL_UART_CLEAR_NEFLAG(drv->huart);
    __HAL_UART_CLEAR_PEFLAG(drv->huart);
    return HAL_UART_Receive_IT(drv->huart, &drv->rx_it_byte, 1U) == HAL_OK;
}

/* RX yolu: DMA varsa circular DMA, yoksa bayt-bayt IT (USART1 gibi DMA'sız örnekler). */
static bool prv_StartRx(UartRaw_Handle_t *drv)
{
    if (drv->huart->hdmarx != NULL)
    {
        return prv_StartRxDma(drv);
    }
    __HAL_UART_DISABLE_IT(drv->huart, UART_IT_IDLE);
    return prv_StartRxIt(drv);
}

static void prv_KickTx(UartRaw_Handle_t *drv)
{
    uint32_t pm = prv_EnterCritical();

    if (drv->tx_busy || drv->need_recover)
    {
        prv_ExitCritical(pm);
        return;
    }

    if (drv->tx_head == drv->tx_tail)
    {
        prv_ExitCritical(pm);
        return;
    }

    uint16_t len = drv->tx_sizes[drv->tx_tail];
    if (len == 0U || len > UART_RAW_TX_MAX_CHUNK)
    {
        drv->tx_tail = (uint8_t)((drv->tx_tail + 1U) % UART_RAW_TX_QUEUE_LEN);
        prv_ExitCritical(pm);
        return;
    }

    memcpy(drv->tx_active_buf, drv->tx_queue[drv->tx_tail], len);
    drv->tx_tail = (uint8_t)((drv->tx_tail + 1U) % UART_RAW_TX_QUEUE_LEN);
    drv->tx_busy = true;
    prv_ExitCritical(pm);

    HAL_StatusTypeDef st;
    if (drv->huart->hdmatx != NULL)
    {
        st = HAL_UART_Transmit_DMA(drv->huart, drv->tx_active_buf, len);
    }
    else
    {
        st = HAL_UART_Transmit_IT(drv->huart, drv->tx_active_buf, len);
    }

    if (st != HAL_OK)
    {
        pm = prv_EnterCritical();
        drv->tx_busy = false;
        drv->need_recover = true;
        prv_ExitCritical(pm);
    }
}

/* ---------------- Genel Fonksiyonlar ---------------- */

bool UartRaw_Init(UartRaw_Handle_t *drv, UART_HandleTypeDef *huart)
{
    if (drv == NULL || huart == NULL)
    {
        return false;
    }

    memset(drv, 0, sizeof(*drv));
    drv->huart = huart;

    return prv_StartRx(drv);
}

void UartRaw_FlushRx(UartRaw_Handle_t *drv)
{
    if (drv == NULL)
    {
        return;
    }
    drv->sw_rx_head = 0U;
    drv->sw_rx_tail = 0U;
    memset(drv->sw_rx_buf, 0, sizeof(drv->sw_rx_buf));
}

void UartRaw_Recover(UartRaw_Handle_t *drv)
{
    if (drv == NULL || drv->huart == NULL)
    {
        return;
    }

    __HAL_UART_DISABLE_IT(drv->huart, UART_IT_IDLE);
    HAL_UART_Abort(drv->huart);

    /* Buffer'ları temizle ve DMA/UART durumunu sıfırla */
    UartRaw_FlushRx(drv);
    drv->tx_busy = false;
    drv->need_recover = false;
    drv->stats.recoveries++;

    prv_StartRx(drv);
    prv_KickTx(drv);
}

void UartRaw_Process(UartRaw_Handle_t *drv)
{
    if (drv == NULL || drv->huart == NULL)
    {
        return;
    }

    if (drv->need_recover)
    {
        UartRaw_Recover(drv);
        return;
    }

    prv_PullDmaToSwRx(drv);

    if (drv->need_recover)
    {
        UartRaw_Recover(drv);
        return;
    }

    prv_KickTx(drv);
}

uint16_t UartRaw_Available(const UartRaw_Handle_t *drv)
{
    if (drv == NULL)
    {
        return 0U;
    }

    if (drv->sw_rx_head >= drv->sw_rx_tail)
    {
        return (uint16_t)(drv->sw_rx_head - drv->sw_rx_tail);
    }
    return (uint16_t)((UART_RAW_SW_RX_SIZE - drv->sw_rx_tail) + drv->sw_rx_head);
}

uint16_t UartRaw_Read(UartRaw_Handle_t *drv, uint8_t *dst, uint16_t max_len)
{
    if (drv == NULL || dst == NULL || max_len == 0U)
    {
        return 0U;
    }

    uint16_t count = 0U;
    while (count < max_len && drv->sw_rx_tail != drv->sw_rx_head)
    {
        dst[count++] = drv->sw_rx_buf[drv->sw_rx_tail];
        drv->sw_rx_tail = (uint16_t)((drv->sw_rx_tail + 1U) % UART_RAW_SW_RX_SIZE);
    }
    return count;
}

bool UartRaw_Send(UartRaw_Handle_t *drv, const uint8_t *data, uint16_t len)
{
    if (drv == NULL || data == NULL || len == 0U || len > UART_RAW_TX_MAX_CHUNK)
    {
        return false;
    }

    uint32_t pm = prv_EnterCritical();
    uint8_t next = (uint8_t)((drv->tx_head + 1U) % UART_RAW_TX_QUEUE_LEN);
    if (next == drv->tx_tail)
    {
        drv->stats.tx_dropped++;
        prv_ExitCritical(pm);
        return false;
    }

    memcpy(drv->tx_queue[drv->tx_head], data, len);
    drv->tx_sizes[drv->tx_head] = len;
    drv->tx_head = next;
    drv->stats.tx_enqueued++;
    prv_ExitCritical(pm);

    prv_KickTx(drv);
    return true;
}

/* ---------------- Kesme ve Callback Kancaları ---------------- */

void UartRaw_IRQHandler(UartRaw_Handle_t *drv)
{
    if (drv == NULL || drv->huart == NULL)
    {
        return;
    }

    if (__HAL_UART_GET_FLAG(drv->huart, UART_FLAG_IDLE) != RESET)
    {
        __HAL_UART_CLEAR_IDLEFLAG(drv->huart);
        prv_PullDmaToSwRx(drv);
    }
}

void UartRaw_RxCpltCallback(UartRaw_Handle_t *drv, UART_HandleTypeDef *huart)
{
    if (drv == NULL || drv->huart == NULL || huart != drv->huart)
    {
        return;
    }
    if (drv->huart->hdmarx != NULL)
    {
        /* DMA RX yolu IDLE kesmesi + UartRaw_IRQHandler ile ilerler. */
        return;
    }

    prv_SwRxPushByte(drv, drv->rx_it_byte);
    if (!drv->need_recover)
    {
        if (HAL_UART_Receive_IT(drv->huart, &drv->rx_it_byte, 1U) != HAL_OK)
        {
            drv->need_recover = true;
        }
    }
}

void UartRaw_TxCpltCallback(UartRaw_Handle_t *drv, UART_HandleTypeDef *huart)
{
    if (drv == NULL || huart != drv->huart)
    {
        return;
    }

    drv->stats.tx_sent_chunks++;
    drv->tx_busy = false;
    prv_KickTx(drv);
}

void UartRaw_ErrorCallback(UartRaw_Handle_t *drv, UART_HandleTypeDef *huart)
{
    if (drv == NULL || huart != drv->huart)
    {
        return;
    }

    drv->need_recover = true;
}
