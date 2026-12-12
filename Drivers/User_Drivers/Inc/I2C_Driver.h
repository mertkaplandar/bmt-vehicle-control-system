#ifndef I2C_DRIVER_H
#define I2C_DRIVER_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

/* ========================================================================= */
/* Configuration Macros                                                      */
/* ========================================================================= */

#ifndef I2C_DRV_USE_DMA
#define I2C_DRV_USE_DMA 0U
#endif

#ifndef I2C_DRV_RX_RING_SIZE
#define I2C_DRV_RX_RING_SIZE 256U
#endif

#ifndef I2C_DRV_TX_RING_SIZE
#define I2C_DRV_TX_RING_SIZE 256U
#endif

#ifndef I2C_DRV_TX_MAX_CHUNK
#define I2C_DRV_TX_MAX_CHUNK 128U
#endif

#ifndef I2C_DRV_MASTER_QUEUE_LEN
#define I2C_DRV_MASTER_QUEUE_LEN 16U
#endif

#ifndef I2C_DRV_MAX_SLAVE_ADDR
#define I2C_DRV_MAX_SLAVE_ADDR 4U
#endif

/* ========================================================================= */
/* Public Types                                                              */
/* ========================================================================= */

/** I2C speed presets (Hz) */
typedef enum
{
    I2C_SPEED_STANDARD  = 100000U,  /* 100 kHz */
    I2C_SPEED_FAST      = 400000U,  /* 400 kHz */
    I2C_SPEED_FAST_PLUS = 1000000U  /* 1 MHz   */
} I2C_Speed_t;

/** Master transfer descriptor */
typedef struct
{
    uint16_t        dev_addr;       /* 7-bit slave address << 1 */
    uint8_t         *tx_buf;        /* TX buffer (NULL if tx_len == 0) */
    uint16_t        tx_len;         /* TX byte count */
    uint8_t         *rx_buf;        /* RX buffer (NULL if rx_len == 0) */
    uint16_t        rx_len;         /* RX byte count */
    bool            restart;        /* Repeated start between TX and RX (mem read) */
    void            (*callback)(bool ok, void *arg); /* Completion callback */
    void            *cb_arg;        /* User argument for callback */
} I2C_MasterXfer_t;

/** Slave event codes */
#define I2C_EV_TX_REQUEST   0x01U  /* Master reads from slave -> slave must provide TX data */
#define I2C_EV_RX_REQUEST   0x02U  /* Master writes to slave -> slave prepares RX */
#define I2C_EV_TX_DONE      0x03U  /* Slave TX completed */
#define I2C_EV_RX_DONE      0x04U  /* Slave RX completed */
#define I2C_EV_LISTEN_DONE  0x05U  /* Listen mode ended */

/** Slave event callback */
typedef void (*I2C_SlaveEventCb_t)(uint8_t event, uint8_t *data, uint16_t len, void *arg);

/** Driver statistics */
typedef struct
{
    volatile uint32_t rx_bytes;
    volatile uint32_t tx_bytes;
    volatile uint32_t rx_errors;
    volatile uint32_t tx_errors;
    volatile uint32_t arbitration_lost;
    volatile uint32_t nack_errors;
    volatile uint32_t bus_errors;
    volatile uint32_t overrun_errors;
    volatile uint32_t timeout_errors;
    volatile uint32_t recoveries;
} I2C_DrvStats_t;

/** Driver handle */
typedef struct
{
    I2C_HandleTypeDef *hi2c;                /* HAL I2C handle */

    /* RX Ring Buffer (shared master RX + slave RX) */
    uint8_t         rx_ring[I2C_DRV_RX_RING_SIZE];
    volatile uint16_t rx_head;
    volatile uint16_t rx_tail;

    /* Master TX Queue */
    I2C_MasterXfer_t mq[I2C_DRV_MASTER_QUEUE_LEN];
    volatile uint8_t mq_head;
    volatile uint8_t mq_tail;
    volatile bool    tx_busy;

    /* Slave configuration */
    uint16_t        slave_addrs[I2C_DRV_MAX_SLAVE_ADDR];
    uint8_t         slave_addr_count;
    I2C_SlaveEventCb_t slave_cb;
    void            *slave_cb_arg;
    volatile bool   is_slave_mode;

    /* DMA support (conditional) */
#if I2C_DRV_USE_DMA
    uint16_t        dma_last_idx;
#endif

    /* Error recovery */
    volatile bool   need_recover;

    /* Statistics */
    I2C_DrvStats_t  stats;
} I2C_DrvHandle_t;

/* ========================================================================= */
/* Public API                                                                */
/* ========================================================================= */

/* ---- Core Init/Deinit/Config ------------------------------------------- */

bool I2C_Drv_Init(I2C_DrvHandle_t *drv, I2C_HandleTypeDef *hi2c);
void I2C_Drv_DeInit(I2C_DrvHandle_t *drv);
bool I2C_Drv_SetSpeed(I2C_DrvHandle_t *drv, I2C_Speed_t speed);
bool I2C_Drv_Slave_Config(I2C_DrvHandle_t *drv, const uint16_t *addrs, uint8_t count,
                          I2C_SlaveEventCb_t cb, void *arg);
bool I2C_Drv_Slave_Enable(I2C_DrvHandle_t *drv);
void I2C_Drv_Slave_Disable(I2C_DrvHandle_t *drv);

/* ---- Master Queue API --------------------------------------------------- */

bool I2C_Drv_Master_Transmit(I2C_DrvHandle_t *drv, uint16_t dev_addr,
                             const uint8_t *data, uint16_t len,
                             void (*callback)(bool ok, void *arg), void *arg);
bool I2C_Drv_Master_Receive(I2C_DrvHandle_t *drv, uint16_t dev_addr,
                            uint8_t *data, uint16_t len,
                            void (*callback)(bool ok, void *arg), void *arg);
bool I2C_Drv_Master_MemRead(I2C_DrvHandle_t *drv, uint16_t dev_addr,
                            uint16_t mem_addr, uint8_t mem_addr_size,
                            uint8_t *data, uint16_t len,
                            void (*callback)(bool ok, void *arg), void *arg);
bool I2C_Drv_Master_MemWrite(I2C_DrvHandle_t *drv, uint16_t dev_addr,
                             uint16_t mem_addr, uint8_t mem_addr_size,
                             const uint8_t *data, uint16_t len,
                             void (*callback)(bool ok, void *arg), void *arg);

/* ---- Main Loop Processing ----------------------------------------------- */

void I2C_Drv_Process(I2C_DrvHandle_t *drv);

/* ---- IRQ Handlers (route from stm32f4xx_it.c) --------------------------- */

void I2C_Drv_EV_IRQHandler(I2C_DrvHandle_t *drv);
void I2C_Drv_ER_IRQHandler(I2C_DrvHandle_t *drv);

#if I2C_DRV_USE_DMA
void I2C_Drv_DMA_RX_IRQHandler(I2C_DrvHandle_t *drv);
void I2C_Drv_DMA_TX_IRQHandler(I2C_DrvHandle_t *drv);
#endif

/* ---- Slave TX (call from EV_TX_REQUEST callback) ------------------------ */

bool I2C_Drv_Slave_Transmit(I2C_DrvHandle_t *drv, const uint8_t *data, uint16_t len);

/* ---- Utilities & Stats -------------------------------------------------- */

void I2C_Drv_Recover(I2C_DrvHandle_t *drv);
void I2C_Drv_FlushRx(I2C_DrvHandle_t *drv);
uint16_t I2C_Drv_RxAvailable(const I2C_DrvHandle_t *drv);
uint16_t I2C_Drv_Read(I2C_DrvHandle_t *drv, uint8_t *dst, uint16_t max_len);
void I2C_Drv_GetStats(const I2C_DrvHandle_t *drv, I2C_DrvStats_t *out_stats);

/* ========================================================================= */
/* HAL Callback Implementations (defined in I2C_Driver.c)                   */
/* ========================================================================= */

/* These are NOT declared here to avoid duplicate definition errors.
 * I2C_Driver.c provides:
 *   HAL_I2C_MasterTxCpltCallback
 *   HAL_I2C_MasterRxCpltCallback
 *   HAL_I2C_MemTxCpltCallback
 *   HAL_I2C_MemRxCpltCallback
 *   HAL_I2C_SlaveTxCpltCallback
 *   HAL_I2C_SlaveRxCpltCallback
 *   HAL_I2C_AddrCallback
 *   HAL_I2C_ListenCpltCallback
 *   HAL_I2C_ErrorCallback
 */

#endif /* I2C_DRIVER_H */
