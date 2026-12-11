#include "../../User_Drivers/Inc/SPI_Driver.h"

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

static void prv_CsLow(SpiRaw_Handle_t *drv)
{
    if (drv->cs_port != NULL)
    {
        HAL_GPIO_WritePin(drv->cs_port, drv->cs_pin, GPIO_PIN_RESET);
    }
}

static void prv_CsHigh(SpiRaw_Handle_t *drv)
{
    if (drv->cs_port != NULL)
    {
        HAL_GPIO_WritePin(drv->cs_port, drv->cs_pin, GPIO_PIN_SET);
    }
}

static bool prv_IsValidPrescaler(uint32_t prescaler)
{
    switch (prescaler)
    {
        case SPI_BAUDRATEPRESCALER_2:
        case SPI_BAUDRATEPRESCALER_4:
        case SPI_BAUDRATEPRESCALER_8:
        case SPI_BAUDRATEPRESCALER_16:
        case SPI_BAUDRATEPRESCALER_32:
        case SPI_BAUDRATEPRESCALER_64:
        case SPI_BAUDRATEPRESCALER_128:
        case SPI_BAUDRATEPRESCALER_256:
            return true;
        default:
            return false;
    }
}

/* HAL, DMA başlatma hatasında hspi->State'i BUSY bırakır (stm32f4xx_hal_spi.c:1945-1974)
 * ve RX akışını açık bırakabilir. Abort, iki DMA'yı ve SPI'yı kapatıp READY'ye döndürür. */
static bool prv_BusRecover(SpiRaw_Handle_t *drv)
{
    HAL_StatusTypeDef st = HAL_SPI_Abort(drv->hspi);
    __HAL_SPI_CLEAR_OVRFLAG(drv->hspi);
    return (st == HAL_OK) && (drv->hspi->State == HAL_SPI_STATE_READY);
}

static bool prv_StartJob(SpiRaw_Handle_t *drv, SpiRaw_XferMode_t mode,
                         const uint8_t *tx, uint8_t *rx, uint16_t len,
                         SpiRaw_DoneCb_t cb)
{
    if (drv == NULL || drv->hspi == NULL)
    {
        return false;
    }

    /* Handle'a DMA bağlı olmalı; HAL'ın assert'i kapalıyken NULL DMA hard-fault olur. */
    if (drv->hspi->hdmatx == NULL || drv->hspi->hdmarx == NULL)
    {
        drv->stats.invalid_args++;
        return false;
    }

    if (len == 0U)
    {
        drv->stats.invalid_args++;
        return false;
    }

    if (((mode == SPI_RAW_XFER_TX || mode == SPI_RAW_XFER_TXRX) && (tx == NULL)) ||
        ((mode == SPI_RAW_XFER_RX || mode == SPI_RAW_XFER_TXRX) && (rx == NULL)))
    {
        drv->stats.invalid_args++;
        return false;
    }

    /* 2LINES master RX'te HAL, MOSI'ye rx tamponunun içeriğini yollar
     * (stm32f4xx_hal_spi.c:1770-1778). Sessiz bozulma yerine reddet;
     * bunun yerine TransmitReceiveAsync + 0xFF tamponu kullanılır. */
    if (mode == SPI_RAW_XFER_RX &&
        drv->hspi->Init.Direction == SPI_DIRECTION_2LINES &&
        drv->hspi->Init.Mode == SPI_MODE_MASTER)
    {
        drv->stats.invalid_args++;
        return false;
    }

    uint32_t pm = prv_EnterCritical();
    if (drv->state == SPI_RAW_BUSY)
    {
        drv->stats.busy_rejects++;
        prv_ExitCritical(pm);
        return false;
    }

    drv->done_cb    = cb;
    drv->xfer_len   = len;
    drv->mode       = mode;
    drv->start_tick = HAL_GetTick();
    drv->state      = SPI_RAW_BUSY;
    drv->stats.xfers_started++;
    prv_ExitCritical(pm);

    if (drv->cs_mode == SPI_RAW_CS_AUTO)
    {
        prv_CsLow(drv);
    }

    HAL_StatusTypeDef hst;

    switch (mode)
    {
        case SPI_RAW_XFER_TX:
            hst = HAL_SPI_Transmit_DMA(drv->hspi, (uint8_t *)tx, len);
            break;

        case SPI_RAW_XFER_RX:
            hst = HAL_SPI_Receive_DMA(drv->hspi, rx, len);
            break;

        case SPI_RAW_XFER_TXRX:
        default:
            hst = HAL_SPI_TransmitReceive_DMA(drv->hspi, (uint8_t *)tx, rx, len);
            break;
    }

    if (hst != HAL_OK)
    {
        /* HAL durumu BUSY bırakmış olabilir; bus kurtarılmadan IDLE'a dönülmez. */
        bool recovered = prv_BusRecover(drv);

        pm = prv_EnterCritical();
        drv->done_cb = NULL;
        drv->state   = recovered ? SPI_RAW_IDLE : SPI_RAW_FAULT;
        drv->stats.errors++;
        prv_ExitCritical(pm);

        if (drv->cs_mode == SPI_RAW_CS_AUTO)
        {
            prv_CsHigh(drv);
        }
        return false;
    }

    return true;
}

static void prv_Complete(SpiRaw_Handle_t *drv, bool ok)
{
    SpiRaw_DoneCb_t cb = drv->done_cb;
    drv->done_cb = NULL;

    drv->state = ok ? SPI_RAW_IDLE : SPI_RAW_FAULT;

    if (ok)
    {
        drv->stats.xfers_done++;
        drv->stats.bytes_total += drv->xfer_len;
    }

    /* CS, callback'ten önce bırakılır; callback içinden yeni iş başlatılabilir. */
    if (drv->cs_mode == SPI_RAW_CS_AUTO)
    {
        prv_CsHigh(drv);
    }

    if (cb != NULL)
    {
        cb(drv, ok);
    }
}

/* ---------------- Genel Fonksiyonlar ---------------- */

bool SpiRaw_Init(SpiRaw_Handle_t *drv, SPI_HandleTypeDef *hspi,
                 GPIO_TypeDef *cs_port, uint16_t cs_pin)
{
    if (drv == NULL || hspi == NULL || hspi->Instance == NULL)
    {
        return false;
    }

    memset(drv, 0, sizeof(*drv));
    drv->hspi       = hspi;
    drv->cs_port    = cs_port;
    drv->cs_pin     = cs_pin;
    drv->cs_mode    = SPI_RAW_CS_AUTO;
    drv->timeout_ms = SPI_RAW_DEFAULT_TIMEOUT_MS;
    drv->mode       = SPI_RAW_XFER_TXRX;
    drv->state      = SPI_RAW_IDLE;

    /* DMA tarafı CubeMX'te kurulmuş olmalı; eksikse sessizce yarım çalışma yok. */
    if (hspi->hdmatx == NULL || hspi->hdmarx == NULL)
    {
        drv->stats.invalid_args++;
        return false;
    }

    prv_CsHigh(drv);
    return true;
}

void SpiRaw_DeInit(SpiRaw_Handle_t *drv)
{
    if (drv == NULL)
    {
        return;
    }

    SpiRaw_Abort(drv, false);
    if (drv->cs_mode == SPI_RAW_CS_AUTO)
    {
        prv_CsHigh(drv);
    }
    drv->state = SPI_RAW_IDLE;
}

void SpiRaw_Process(SpiRaw_Handle_t *drv)
{
    if (drv == NULL || drv->timeout_ms == 0U || drv->state != SPI_RAW_BUSY)
    {
        return;
    }

    if ((HAL_GetTick() - drv->start_tick) >= drv->timeout_ms)
    {
        drv->stats.timeouts++;
        SpiRaw_Abort(drv, true);
    }
}

void SpiRaw_Abort(SpiRaw_Handle_t *drv, bool invoke_cb)
{
    if (drv == NULL || drv->hspi == NULL)
    {
        return;
    }

    /* Durum ve callback, abort sürerken gelen tamamlanma kesmesine karşı
     * tek adımda kapatılır; aksi halde eski iş iki kez raporlanabilir. */
    uint32_t pm = prv_EnterCritical();
    SpiRaw_DoneCb_t cb = drv->done_cb;
    bool was_busy = (drv->state == SPI_RAW_BUSY);

    drv->done_cb = NULL;
    drv->state   = SPI_RAW_IDLE;
    prv_ExitCritical(pm);

    bool ok = prv_BusRecover(drv);

    pm = prv_EnterCritical();
    drv->state = ok ? SPI_RAW_IDLE : SPI_RAW_FAULT;
    if (was_busy)
    {
        drv->stats.recoveries++;
    }
    if (!ok)
    {
        drv->stats.errors++;
    }
    prv_ExitCritical(pm);

    if (drv->cs_mode == SPI_RAW_CS_AUTO)
    {
        prv_CsHigh(drv);
    }

    if (invoke_cb && cb != NULL)
    {
        cb(drv, false);
    }
}

bool SpiRaw_TransmitReceiveAsync(SpiRaw_Handle_t *drv, const uint8_t *tx, uint8_t *rx,
                                 uint16_t len, SpiRaw_DoneCb_t cb)
{
    return prv_StartJob(drv, SPI_RAW_XFER_TXRX, tx, rx, len, cb);
}

bool SpiRaw_TransmitAsync(SpiRaw_Handle_t *drv, const uint8_t *tx,
                          uint16_t len, SpiRaw_DoneCb_t cb)
{
    return prv_StartJob(drv, SPI_RAW_XFER_TX, tx, NULL, len, cb);
}

bool SpiRaw_ReceiveAsync(SpiRaw_Handle_t *drv, uint8_t *rx,
                         uint16_t len, SpiRaw_DoneCb_t cb)
{
    return prv_StartJob(drv, SPI_RAW_XFER_RX, NULL, rx, len, cb);
}

bool SpiRaw_SetPrescaler(SpiRaw_Handle_t *drv, uint32_t prescaler)
{
    if (drv == NULL || drv->hspi == NULL)
    {
        return false;
    }

    if (!prv_IsValidPrescaler(prescaler))
    {
        drv->stats.invalid_args++;
        return false;
    }

    /* İş sürerken veya HAL meşgulken HAL_SPI_Init DMA'yı bozar; kontrol ve
     * yeniden init tek kritik bölgede, araya iş girmesin. */
    uint32_t pm = prv_EnterCritical();

    if (drv->state != SPI_RAW_IDLE || drv->hspi->State != HAL_SPI_STATE_READY)
    {
        prv_ExitCritical(pm);
        return false;
    }

    drv->hspi->Init.BaudRatePrescaler = prescaler;

    if (HAL_SPI_Init(drv->hspi) != HAL_OK)
    {
        prv_ExitCritical(pm);
        drv->stats.errors++;
        return false;
    }

    prv_ExitCritical(pm);
    return true;
}

void SpiRaw_SetCsMode(SpiRaw_Handle_t *drv, SpiRaw_CsMode_t mode)
{
    if (drv == NULL)
    {
        return;
    }

    drv->cs_mode = mode;
}

void SpiRaw_CsWrite(SpiRaw_Handle_t *drv, bool level)
{
    if (drv == NULL || drv->cs_port == NULL)
    {
        return;
    }

    HAL_GPIO_WritePin(drv->cs_port, drv->cs_pin,
                      level ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void SpiRaw_SetTimeout(SpiRaw_Handle_t *drv, uint32_t timeout_ms)
{
    if (drv == NULL)
    {
        return;
    }

    drv->timeout_ms = timeout_ms;
}

bool SpiRaw_IsBusy(const SpiRaw_Handle_t *drv)
{
    return (drv != NULL) && (drv->state == SPI_RAW_BUSY);
}

/* ---------------- Kesme ve Callback Kancaları ---------------- */

void SpiRaw_TxRxCpltCallback(SpiRaw_Handle_t *drv, SPI_HandleTypeDef *hspi)
{
    if (drv == NULL || hspi != drv->hspi || drv->state != SPI_RAW_BUSY)
    {
        return;
    }

    prv_Complete(drv, true);
}

void SpiRaw_TxCpltCallback(SpiRaw_Handle_t *drv, SPI_HandleTypeDef *hspi)
{
    if (drv == NULL || hspi != drv->hspi || drv->state != SPI_RAW_BUSY)
    {
        return;
    }

    prv_Complete(drv, true);
}

void SpiRaw_RxCpltCallback(SpiRaw_Handle_t *drv, SPI_HandleTypeDef *hspi)
{
    if (drv == NULL || hspi != drv->hspi || drv->state != SPI_RAW_BUSY)
    {
        return;
    }

    prv_Complete(drv, true);
}

void SpiRaw_ErrorCallback(SpiRaw_Handle_t *drv, SPI_HandleTypeDef *hspi)
{
    if (drv == NULL || hspi != drv->hspi || drv->state != SPI_RAW_BUSY)
    {
        return;
    }

    drv->stats.errors++;
    prv_Complete(drv, false);
}
