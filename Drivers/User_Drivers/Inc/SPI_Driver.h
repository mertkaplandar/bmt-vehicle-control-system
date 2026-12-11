#ifndef SPI_RAW_DRV_H
#define SPI_RAW_DRV_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

/* İş sürerken zaman aşımı (ms). 0 = kapalı. */
#define SPI_RAW_DEFAULT_TIMEOUT_MS   100U
/* Tek transfer üst sınırı (DMA NDTR 16-bit). len uint16_t olduğu için doğal sınır. */
#define SPI_RAW_MAX_XFER_LEN         65535U

typedef enum
{
    SPI_RAW_IDLE = 0,
    SPI_RAW_BUSY,
    SPI_RAW_FAULT
} SpiRaw_State_t;

typedef enum
{
    SPI_RAW_CS_AUTO = 0,   /* Sürücü her işte CS çeker/bırakır */
    SPI_RAW_CS_MANUAL      /* CS'yi üst katman yönetir */
} SpiRaw_CsMode_t;

typedef enum
{
    SPI_RAW_XFER_TX = 0,
    SPI_RAW_XFER_RX,
    SPI_RAW_XFER_TXRX
} SpiRaw_XferMode_t;

typedef struct
{
    uint32_t xfers_started;
    uint32_t xfers_done;
    uint32_t bytes_total;
    uint32_t busy_rejects;
    uint32_t invalid_args;
    uint32_t timeouts;
    uint32_t errors;
    uint32_t recoveries;
} SpiRaw_Stats_t;

struct SpiRaw_Handle;
typedef void (*SpiRaw_DoneCb_t)(struct SpiRaw_Handle *drv, bool ok);

/* Bir SPI örneği tek handle'a aittir: aynı hspi'yi başka kod sürmemeli
 * (abort/kurtarma o örneğin DMA'sını kapatır). */

typedef struct SpiRaw_Handle
{
    SPI_HandleTypeDef *hspi;
    GPIO_TypeDef      *cs_port;
    uint16_t           cs_pin;

    volatile SpiRaw_State_t    state;
    volatile SpiRaw_XferMode_t mode;
    SpiRaw_CsMode_t            cs_mode;
    uint32_t                   timeout_ms;
    uint32_t                   start_tick;
    SpiRaw_DoneCb_t            done_cb;
    uint16_t                   xfer_len;

    SpiRaw_Stats_t             stats;
} SpiRaw_Handle_t;

/* Başlatma / döngü / kurtarma */
bool SpiRaw_Init(SpiRaw_Handle_t *drv, SPI_HandleTypeDef *hspi,
                 GPIO_TypeDef *cs_port, uint16_t cs_pin);
void SpiRaw_DeInit(SpiRaw_Handle_t *drv);
void SpiRaw_Process(SpiRaw_Handle_t *drv);
/* Abort DMA abort işlemi nedeniyle bloklayabilir (tipik birkaç µs, en kötü ~25 ms);
 * ana döngüden çağır, kesme içinden çağırma. */
void SpiRaw_Abort(SpiRaw_Handle_t *drv, bool invoke_cb);

/* Bloklamayan iş başlatma; sonuç done_cb ile bildirilir.
 * done_cb bağlamı: normalde DMA kesmesi, timeout'ta SpiRaw_Process() içinden ana döngü.
 * Callback içinden yeni iş başlatmak güvenlidir; içinde uzun/bloklayan iş yapılmaz.
 * NOT: tx/rx tamponları done_cb çalışana kadar geçerli kalmalı (stack tamponu kullanma).
 * NOT: 2LINES master yapılandırmasında ReceiveAsync reddedilir; HAL, MOSI'ye rx tamponunun
 *      içeriğini yollar (stm32f4xx_hal_spi.c:1770-1778). SD okuması için TransmitReceiveAsync
 *      + 0xFF tamponu kullan. */
bool SpiRaw_TransmitReceiveAsync(SpiRaw_Handle_t *drv, const uint8_t *tx, uint8_t *rx,
                                 uint16_t len, SpiRaw_DoneCb_t cb);
bool SpiRaw_TransmitAsync(SpiRaw_Handle_t *drv, const uint8_t *tx,
                          uint16_t len, SpiRaw_DoneCb_t cb);
bool SpiRaw_ReceiveAsync(SpiRaw_Handle_t *drv, uint8_t *rx,
                         uint16_t len, SpiRaw_DoneCb_t cb);

/* Yapılandırma */
bool SpiRaw_SetPrescaler(SpiRaw_Handle_t *drv, uint32_t prescaler);
void SpiRaw_SetCsMode(SpiRaw_Handle_t *drv, SpiRaw_CsMode_t mode);
void SpiRaw_CsWrite(SpiRaw_Handle_t *drv, bool level);
void SpiRaw_SetTimeout(SpiRaw_Handle_t *drv, uint32_t timeout_ms);
bool SpiRaw_IsBusy(const SpiRaw_Handle_t *drv);

/* HAL callback bağlantıları (main.c'den yönlendirilir; ISR bağlamı) */
void SpiRaw_TxRxCpltCallback(SpiRaw_Handle_t *drv, SPI_HandleTypeDef *hspi);
void SpiRaw_TxCpltCallback(SpiRaw_Handle_t *drv, SPI_HandleTypeDef *hspi);
void SpiRaw_RxCpltCallback(SpiRaw_Handle_t *drv, SPI_HandleTypeDef *hspi);
void SpiRaw_ErrorCallback(SpiRaw_Handle_t *drv, SPI_HandleTypeDef *hspi);

#endif /* SPI_RAW_DRV_H */
