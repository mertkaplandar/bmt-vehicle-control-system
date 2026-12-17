#include "../../User_Drivers/Inc/I2C_Driver.h"

#include <string.h>

/* I2C base addresses (from stm32f407xx.h) - needed for prv_I2cIndex */
#ifndef I2C1_BASE
#define I2C1_BASE             (0x40005400UL)
#endif
#ifndef I2C2_BASE
#define I2C2_BASE             (0x40005800UL)
#endif
#ifndef I2C3_BASE
#define I2C3_BASE             (0x40005C00UL)
#endif

/* ========================================================================= */
/* Internal Storage for Master Queue TX Data                                 */
/* ========================================================================= */
/* Since I2C_MasterXfer_t uses pointers and the header doesn't include
 * TX data buffers in the handle, we provide per-instance static storage.
 * STM32F407 has 3 I2C peripherals (I2C1/2/3). */
static uint8_t s_mq_tx_buf[3][I2C_DRV_MASTER_QUEUE_LEN][I2C_DRV_TX_MAX_CHUNK];

/* Driver registry: maps HAL I2C handle -> driver handle.
 * Supports up to 3 I2C instances (I2C1/2/3). */
static I2C_DrvHandle_t *s_drv_registry[3] = {NULL, NULL, NULL};

static inline int prv_I2cIndex(const I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == (I2C_TypeDef *)I2C1_BASE) return 0;
    if (hi2c->Instance == (I2C_TypeDef *)I2C2_BASE) return 1;
    if (hi2c->Instance == (I2C_TypeDef *)I2C3_BASE) return 2;
    return -1;
}

static inline I2C_DrvHandle_t *prv_FindDrv(const I2C_HandleTypeDef *hi2c)
{
    int idx = prv_I2cIndex(hi2c);
    if (idx < 0) return NULL;
    return s_drv_registry[idx];
}

static inline void prv_RegisterDrv(I2C_DrvHandle_t *drv)
{
    int idx = prv_I2cIndex(drv->hi2c);
    if (idx >= 0)
    {
        s_drv_registry[idx] = drv;
    }
}

static inline void prv_UnregisterDrv(const I2C_DrvHandle_t *drv)
{
    int idx = prv_I2cIndex(drv->hi2c);
    if (idx >= 0 && s_drv_registry[idx] == drv)
    {
        s_drv_registry[idx] = NULL;
    }
}

/* ========================================================================= */
/* Internal Helpers                                                          */
/* ========================================================================= */

static inline uint32_t prv_EnterCritical(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static inline void prv_ExitCritical(uint32_t primask)
{
    if (primask == 0U)
    {
        __enable_irq();
    }
}

/* Compute I2C duty cycle for STM32F4 based on speed.
 * Standard mode (100 kHz): Duty cycle not used
 * Fast mode (400 kHz): Use 16/9 duty cycle for better timing
 */
static uint32_t prv_GetDutyCycle(I2C_Speed_t speed)
{
    switch (speed)
    {
        case I2C_SPEED_STANDARD:   /* 100 kHz */
            return I2C_DUTYCYCLE_2;
        case I2C_SPEED_FAST:       /* 400 kHz */
            return I2C_DUTYCYCLE_16_9;
        case I2C_SPEED_FAST_PLUS:  /* 1 MHz - not officially supported in STM32F4 standard mode */
            return I2C_DUTYCYCLE_16_9;
        default:
            return I2C_DUTYCYCLE_2;
    }
}

/* ========================================================================= */
/* Core Init/Deinit/Config                                                   */
/* ========================================================================= */

bool I2C_Drv_Init(I2C_DrvHandle_t *drv, I2C_HandleTypeDef *hi2c)
{
    if (drv == NULL || hi2c == NULL)
    {
        return false;
    }

    /* Zero the entire handle */
    memset(drv, 0, sizeof(*drv));

    /* Store HAL handle */
    drv->hi2c = hi2c;

    /* Register this driver instance for callback lookup */
    prv_RegisterDrv(drv);

    /* Ring buffers already zeroed by memset */

    /* Statistics already zeroed by memset */

    /* State flags already zeroed by memset:
     * need_recover = false
     * is_slave_mode = false
     * slave_addr_count = 0
     * tx_busy = false
     * mq_head = 0, mq_tail = 0
     */

    return true;
}

void I2C_Drv_DeInit(I2C_DrvHandle_t *drv)
{
    if (drv == NULL || drv->hi2c == NULL)
    {
        return;
    }

    /* Disable peripheral */
    __HAL_I2C_DISABLE(drv->hi2c);

    /* Unregister from callback registry */
    prv_UnregisterDrv(drv);

    /* Clear handle reference */
    drv->hi2c = NULL;

    /* Reset state flags */
    drv->is_slave_mode = false;
    drv->need_recover = false;
    drv->slave_addr_count = 0;
    drv->slave_cb = NULL;
    drv->slave_cb_arg = NULL;
}

bool I2C_Drv_SetSpeed(I2C_DrvHandle_t *drv, I2C_Speed_t speed)
{
    if (drv == NULL || drv->hi2c == NULL)
    {
        return false;
    }

    /* Update HAL handle configuration for STM32F4 */
    drv->hi2c->Init.ClockSpeed = (uint32_t)speed;
    drv->hi2c->Init.DutyCycle = prv_GetDutyCycle(speed);

    /* Re-initialize the peripheral with new speed */
    if (HAL_I2C_Init(drv->hi2c) != HAL_OK)
    {
        return false;
    }

    return true;
}

bool I2C_Drv_Slave_Config(I2C_DrvHandle_t *drv, const uint16_t *addrs, uint8_t count,
                          I2C_SlaveEventCb_t cb, void *arg)
{
    if (drv == NULL || addrs == NULL || count == 0U || count > I2C_DRV_MAX_SLAVE_ADDR)
    {
        return false;
    }

    uint32_t pm = prv_EnterCritical();

    /* Copy slave addresses (7-bit addresses) */
    for (uint8_t i = 0U; i < count; i++)
    {
        drv->slave_addrs[i] = addrs[i];
    }
    drv->slave_addr_count = count;

    /* Store callback */
    drv->slave_cb = cb;
    drv->slave_cb_arg = arg;

    prv_ExitCritical(pm);

    return true;
}

bool I2C_Drv_Slave_Enable(I2C_DrvHandle_t *drv)
{
    if (drv == NULL || drv->hi2c == NULL || drv->slave_addr_count == 0U)
    {
        return false;
    }

    /* Configure slave addresses in HAL init structure */
    drv->hi2c->Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;

    /* Primary address */
    drv->hi2c->Init.OwnAddress1 = drv->slave_addrs[0];

    /* Secondary address (dual addressing mode) if more than 1 address */
    if (drv->slave_addr_count > 1U)
    {
        drv->hi2c->Init.DualAddressMode = I2C_DUALADDRESS_ENABLE;
        drv->hi2c->Init.OwnAddress2 = drv->slave_addrs[1] << 1; /* OwnAddress2 expects 8-bit with LSB=0 */
    }
    else
    {
        drv->hi2c->Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    }

    /* Re-initialize with slave configuration */
    if (HAL_I2C_Init(drv->hi2c) != HAL_OK)
    {
        return false;
    }

    /* Enable listen mode (interrupt-driven) */
    if (HAL_I2C_EnableListen_IT(drv->hi2c) != HAL_OK)
    {
        return false;
    }

    drv->is_slave_mode = true;

    return true;
}

void I2C_Drv_Slave_Disable(I2C_DrvHandle_t *drv)
{
    if (drv == NULL || drv->hi2c == NULL)
    {
        return;
    }

    /* Disable listen mode */
    HAL_I2C_DisableListen_IT(drv->hi2c);

    drv->is_slave_mode = false;
}

/* ========================================================================= */
/* Internal Helpers for Master Queue                                         */
/* ========================================================================= */

static inline uint8_t prv_MqNext(uint8_t idx)
{
    return (uint8_t)((idx + 1U) % I2C_DRV_MASTER_QUEUE_LEN);
}

static bool prv_MqIsFull(const I2C_DrvHandle_t *drv)
{
    return prv_MqNext(drv->mq_head) == drv->mq_tail;
}

static bool prv_MqIsEmpty(const I2C_DrvHandle_t *drv)
{
    return drv->mq_head == drv->mq_tail;
}

static void prv_MqEnqueue(I2C_DrvHandle_t *drv, const I2C_MasterXfer_t *xfer)
{
    uint32_t pm = prv_EnterCritical();
    drv->mq[drv->mq_head] = *xfer;
    drv->mq_head = prv_MqNext(drv->mq_head);
    prv_ExitCritical(pm);
}

static bool prv_MqDequeue(I2C_DrvHandle_t *drv, I2C_MasterXfer_t *xfer)
{
    uint32_t pm = prv_EnterCritical();
    if (prv_MqIsEmpty(drv))
    {
        prv_ExitCritical(pm);
        return false;
    }
    *xfer = drv->mq[drv->mq_tail];
    drv->mq_tail = prv_MqNext(drv->mq_tail);
    prv_ExitCritical(pm);
    return true;
}

/* ========================================================================= */
/* Master Queue API                                                          */
/* ========================================================================= */

bool I2C_Drv_Master_Transmit(I2C_DrvHandle_t *drv, uint16_t dev_addr,
                             const uint8_t *data, uint16_t len,
                             void (*callback)(bool ok, void *arg), void *arg)
{
    if (drv == NULL || drv->hi2c == NULL || data == NULL || len == 0U)
    {
        return false;
    }

    if (prv_MqIsFull(drv))
    {
        return false;
    }

    int i2c_idx = prv_I2cIndex(drv->hi2c);
    if (i2c_idx < 0)
    {
        return false;
    }

    if (len > I2C_DRV_TX_MAX_CHUNK)
    {
        return false;  /* Exceeds max chunk size */
    }

    /* Use static storage for TX buffer at queue head position */
    uint8_t *tx_buf = s_mq_tx_buf[i2c_idx][drv->mq_head];
    memcpy(tx_buf, data, len);

    I2C_MasterXfer_t xfer = {0};
    xfer.dev_addr = dev_addr;
    xfer.tx_buf = tx_buf;
    xfer.tx_len = len;
    xfer.rx_buf = NULL;
    xfer.rx_len = 0U;
    xfer.restart = false;
    xfer.callback = callback;
    xfer.cb_arg = arg;

    prv_MqEnqueue(drv, &xfer);
    return true;
}

bool I2C_Drv_Master_Receive(I2C_DrvHandle_t *drv, uint16_t dev_addr,
                            uint8_t *data, uint16_t len,
                            void (*callback)(bool ok, void *arg), void *arg)
{
    if (drv == NULL || drv->hi2c == NULL || data == NULL || len == 0U)
    {
        return false;
    }

    if (prv_MqIsFull(drv))
    {
        return false;
    }

    I2C_MasterXfer_t xfer = {0};
    xfer.dev_addr = dev_addr;
    xfer.tx_buf = NULL;
    xfer.tx_len = 0U;
    xfer.rx_buf = data;
    xfer.rx_len = len;
    xfer.restart = false;
    xfer.callback = callback;
    xfer.cb_arg = arg;

    prv_MqEnqueue(drv, &xfer);
    return true;
}

bool I2C_Drv_Master_MemRead(I2C_DrvHandle_t *drv, uint16_t dev_addr,
                            uint16_t mem_addr, uint8_t mem_addr_size,
                            uint8_t *data, uint16_t len,
                            void (*callback)(bool ok, void *arg), void *arg)
{
    if (drv == NULL || drv->hi2c == NULL || data == NULL || len == 0U ||
        (mem_addr_size != 1U && mem_addr_size != 2U))
    {
        return false;
    }

    if (prv_MqIsFull(drv))
    {
        return false;
    }

    int i2c_idx = prv_I2cIndex(drv->hi2c);
    if (i2c_idx < 0)
    {
        return false;
    }

    /* Use static storage for TX buffer at queue head position */
    uint8_t *tx_buf = s_mq_tx_buf[i2c_idx][drv->mq_head];
    if (mem_addr_size == 2U)
    {
        tx_buf[0] = (uint8_t)(mem_addr >> 8);
        tx_buf[1] = (uint8_t)(mem_addr & 0xFF);
    }
    else
    {
        tx_buf[0] = (uint8_t)(mem_addr & 0xFF);
    }

    I2C_MasterXfer_t xfer = {0};
    xfer.dev_addr = dev_addr;
    xfer.tx_buf = tx_buf;
    xfer.tx_len = mem_addr_size;
    xfer.rx_buf = data;
    xfer.rx_len = len;
    xfer.restart = true;  /* Repeated start for memory read */
    xfer.callback = callback;
    xfer.cb_arg = arg;

    prv_MqEnqueue(drv, &xfer);
    return true;
}

bool I2C_Drv_Master_MemWrite(I2C_DrvHandle_t *drv, uint16_t dev_addr,
                             uint16_t mem_addr, uint8_t mem_addr_size,
                             const uint8_t *data, uint16_t len,
                             void (*callback)(bool ok, void *arg), void *arg)
{
    if (drv == NULL || drv->hi2c == NULL || data == NULL || len == 0U ||
        (mem_addr_size != 1U && mem_addr_size != 2U))
    {
        return false;
    }

    if (prv_MqIsFull(drv))
    {
        return false;
    }

    int i2c_idx = prv_I2cIndex(drv->hi2c);
    if (i2c_idx < 0)
    {
        return false;
    }

    /* Build TX buffer: mem_addr (1 or 2 bytes) + data */
    uint16_t total_len = mem_addr_size + len;
    if (total_len > I2C_DRV_TX_MAX_CHUNK)
    {
        return false;  /* Exceeds max chunk size */
    }

    /* Use static storage for TX buffer at queue head position */
    uint8_t *tx_buf = s_mq_tx_buf[i2c_idx][drv->mq_head];
    if (mem_addr_size == 2U)
    {
        tx_buf[0] = (uint8_t)(mem_addr >> 8);
        tx_buf[1] = (uint8_t)(mem_addr & 0xFF);
    }
    else
    {
        tx_buf[0] = (uint8_t)(mem_addr & 0xFF);
    }
    memcpy(&tx_buf[mem_addr_size], data, len);

    I2C_MasterXfer_t xfer = {0};
    xfer.dev_addr = dev_addr;
    xfer.tx_buf = tx_buf;
    xfer.tx_len = total_len;
    xfer.rx_buf = NULL;
    xfer.rx_len = 0U;
    xfer.restart = false;
    xfer.callback = callback;
    xfer.cb_arg = arg;

    prv_MqEnqueue(drv, &xfer);
    return true;
}

/* ========================================================================= */
/* Main Loop Processing                                                      */
/* ========================================================================= */

static void prv_StartMasterTransfer(I2C_DrvHandle_t *drv, const I2C_MasterXfer_t *xfer)
{
    HAL_StatusTypeDef status = HAL_ERROR;

    if (xfer->rx_len > 0U && xfer->tx_len > 0U)
    {
        /* Combined write-read (memory read with repeated start) */
#if I2C_DRV_USE_DMA
        status = HAL_I2C_Master_Seq_Transmit_DMA(drv->hi2c, xfer->dev_addr, xfer->tx_buf, xfer->tx_len, I2C_FIRST_FRAME);
        if (status == HAL_OK)
        {
            status = HAL_I2C_Master_Seq_Receive_DMA(drv->hi2c, xfer->dev_addr, xfer->rx_buf, xfer->rx_len, I2C_LAST_FRAME);
        }
#else
        status = HAL_I2C_Master_Seq_Transmit_IT(drv->hi2c, xfer->dev_addr, xfer->tx_buf, xfer->tx_len, I2C_FIRST_FRAME);
        if (status == HAL_OK)
        {
            status = HAL_I2C_Master_Seq_Receive_IT(drv->hi2c, xfer->dev_addr, xfer->rx_buf, xfer->rx_len, I2C_LAST_FRAME);
        }
#endif
    }
    else if (xfer->tx_len > 0U)
    {
        /* Transmit only */
#if I2C_DRV_USE_DMA
        status = HAL_I2C_Master_Transmit_DMA(drv->hi2c, xfer->dev_addr, xfer->tx_buf, xfer->tx_len);
#else
        status = HAL_I2C_Master_Transmit_IT(drv->hi2c, xfer->dev_addr, xfer->tx_buf, xfer->tx_len);
#endif
    }
    else if (xfer->rx_len > 0U)
    {
        /* Receive only */
#if I2C_DRV_USE_DMA
        status = HAL_I2C_Master_Receive_DMA(drv->hi2c, xfer->dev_addr, xfer->rx_buf, xfer->rx_len);
#else
        status = HAL_I2C_Master_Receive_IT(drv->hi2c, xfer->dev_addr, xfer->rx_buf, xfer->rx_len);
#endif
    }

    if (status != HAL_OK)
    {
        /* Transfer failed to start - mark for recovery */
        uint32_t pm = prv_EnterCritical();
        drv->tx_busy = false;
        drv->need_recover = true;
        prv_ExitCritical(pm);
    }
}

void I2C_Drv_Process(I2C_DrvHandle_t *drv)
{
    if (drv == NULL || drv->hi2c == NULL)
    {
        return;
    }

    /* Handle error recovery first */
    if (drv->need_recover)
    {
        I2C_Drv_Recover(drv);
        return;
    }

    /* Process master queue if not busy */
    if (!drv->tx_busy && !prv_MqIsEmpty(drv))
    {
        I2C_MasterXfer_t xfer = {0};
        if (prv_MqDequeue(drv, &xfer))
        {
            uint32_t pm = prv_EnterCritical();
            drv->tx_busy = true;
            prv_ExitCritical(pm);

            prv_StartMasterTransfer(drv, &xfer);
        }
    }
}

/* ========================================================================= */
/* IRQ Handlers (route from stm32f4xx_it.c)                                  */
/* ========================================================================= */

void I2C_Drv_EV_IRQHandler(I2C_DrvHandle_t *drv)
{
    if (drv == NULL || drv->hi2c == NULL)
    {
        return;
    }
    HAL_I2C_EV_IRQHandler(drv->hi2c);
}

void I2C_Drv_ER_IRQHandler(I2C_DrvHandle_t *drv)
{
    if (drv == NULL || drv->hi2c == NULL)
    {
        return;
    }
    HAL_I2C_ER_IRQHandler(drv->hi2c);
}

/* ========================================================================= */
/* HAL Master Callback Implementations                                       */
/* ========================================================================= */

/* Common handler for all master TX complete callbacks */
static void prv_MasterTxComplete(I2C_HandleTypeDef *hi2c)
{
    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL)
    {
        return;
    }

    /* Get the completed transfer from queue tail (the one that was in progress) */
    if (!prv_MqIsEmpty(drv))
    {
        I2C_MasterXfer_t *xfer = &drv->mq[drv->mq_tail];

        /* Update stats */
        uint32_t pm = prv_EnterCritical();
        drv->stats.tx_bytes += xfer->tx_len;
        drv->tx_busy = false;
        /* Advance queue tail */
        drv->mq_tail = prv_MqNext(drv->mq_tail);
        prv_ExitCritical(pm);

        /* Call user callback */
        if (xfer->callback != NULL)
        {
            xfer->callback(true, xfer->cb_arg);
        }
    }
    else
    {
        /* Spurious callback - just clear busy flag */
        uint32_t pm = prv_EnterCritical();
        drv->tx_busy = false;
        prv_ExitCritical(pm);
    }
}

/* Common handler for all master RX complete callbacks */
static void prv_MasterRxComplete(I2C_HandleTypeDef *hi2c)
{
    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL)
    {
        return;
    }

    if (!prv_MqIsEmpty(drv))
    {
        I2C_MasterXfer_t *xfer = &drv->mq[drv->mq_tail];

        /* Update stats */
        uint32_t pm = prv_EnterCritical();
        drv->stats.rx_bytes += xfer->rx_len;
        drv->tx_busy = false;
        /* Advance queue tail */
        drv->mq_tail = prv_MqNext(drv->mq_tail);
        prv_ExitCritical(pm);

        /* Call user callback */
        if (xfer->callback != NULL)
        {
            xfer->callback(true, xfer->cb_arg);
        }
    }
    else
    {
        uint32_t pm = prv_EnterCritical();
        drv->tx_busy = false;
        prv_ExitCritical(pm);
    }
}

#if !I2C_DRV_USE_DMA
void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    prv_MasterTxComplete(hi2c);
}

void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    prv_MasterRxComplete(hi2c);
}

void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    prv_MasterTxComplete(hi2c);
}

void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    prv_MasterRxComplete(hi2c);
}
#endif /* !I2C_DRV_USE_DMA */

/* ========================================================================= */
/* HAL Error Callback Implementation                                         */
/* ========================================================================= */

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL)
    {
        return;
    }

    uint32_t error = HAL_I2C_GetError(hi2c);

    uint32_t pm = prv_EnterCritical();

    /* Categorize and count errors */
    if (error & HAL_I2C_ERROR_BERR)
    {
        drv->stats.bus_errors++;
        drv->need_recover = true;
    }
    if (error & HAL_I2C_ERROR_ARLO)
    {
        drv->stats.arbitration_lost++;
        drv->need_recover = true;
    }
    if (error & HAL_I2C_ERROR_AF)
    {
        drv->stats.nack_errors++;
        /* NACK is not necessarily fatal for master - depends on context */
    }
    if (error & HAL_I2C_ERROR_OVR)
    {
        drv->stats.overrun_errors++;
        drv->need_recover = true;
    }
    if (error & HAL_I2C_ERROR_DMA)
    {
        /* DMA error */
        drv->need_recover = true;
    }
    if (error & HAL_I2C_ERROR_TIMEOUT)
    {
        drv->stats.timeout_errors++;
        drv->need_recover = true;
    }

    /* Generic error counters */
    if (error & (HAL_I2C_ERROR_BERR | HAL_I2C_ERROR_ARLO | HAL_I2C_ERROR_OVR | HAL_I2C_ERROR_DMA | HAL_I2C_ERROR_TIMEOUT))
    {
        drv->stats.tx_errors++;
        drv->stats.rx_errors++;
    }

    /* If TX was busy, clear it and call callback with failure */
    if (drv->tx_busy && !prv_MqIsEmpty(drv))
    {
        I2C_MasterXfer_t *xfer = &drv->mq[drv->mq_tail];
        drv->tx_busy = false;
        drv->mq_tail = prv_MqNext(drv->mq_tail);
        prv_ExitCritical(pm);

        if (xfer->callback != NULL)
        {
            xfer->callback(false, xfer->cb_arg);
        }
    }
    else
    {
        drv->tx_busy = false;
        prv_ExitCritical(pm);
    }
}

/* ========================================================================= */
/* HAL Slave Callback Implementations                                        */
/* ========================================================================= */

/* Helper: ring buffer push for slave RX data */
static inline bool prv_RxRingPush(I2C_DrvHandle_t *drv, uint8_t byte)
{
    uint16_t next_head = (uint16_t)((drv->rx_head + 1U) % I2C_DRV_RX_RING_SIZE);
    if (next_head == drv->rx_tail)
    {
        /* Ring buffer full - overflow */
        drv->stats.rx_errors++;
        return false;
    }
    drv->rx_ring[drv->rx_head] = byte;
    drv->rx_head = next_head;
    return true;
}

/* Helper: start slave RX (IT mode) */
static void prv_StartSlaveRx(I2C_DrvHandle_t *drv)
{
#if I2C_DRV_USE_DMA
    HAL_I2C_Slave_Seq_Receive_DMA(drv->hi2c, drv->rx_ring, I2C_DRV_RX_RING_SIZE, I2C_NEXT_FRAME);
#else
    HAL_I2C_Slave_Seq_Receive_IT(drv->hi2c, drv->rx_ring, I2C_DRV_RX_RING_SIZE, I2C_NEXT_FRAME);
#endif
}

/* Helper: start slave TX (IT mode) */
static void prv_StartSlaveTx(I2C_DrvHandle_t *drv, const uint8_t *data, uint16_t len)
{
#if I2C_DRV_USE_DMA
    HAL_I2C_Slave_Seq_Transmit_DMA(drv->hi2c, (uint8_t *)data, len, I2C_LAST_FRAME);
#else
    HAL_I2C_Slave_Seq_Transmit_IT(drv->hi2c, (uint8_t *)data, len, I2C_LAST_FRAME);
#endif
}

/* Address match callback - determines direction and triggers user callback */
void HAL_I2C_AddrCallback(I2C_HandleTypeDef *hi2c, uint8_t TransferDirection, uint16_t AddrMatchCode)
{
    (void)AddrMatchCode;  /* Not used for single/dual address mode */

    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL || !drv->is_slave_mode || drv->slave_cb == NULL)
    {
        return;
    }

    if (TransferDirection == I2C_DIRECTION_TRANSMIT)
    {
        /* Master reads from slave -> Slave TX */
        drv->slave_cb(I2C_EV_TX_REQUEST, NULL, 0, drv->slave_cb_arg);
        /* User must call I2C_Drv_Slave_Transmit() from the callback to provide data */
    }
    else if (TransferDirection == I2C_DIRECTION_RECEIVE)
    {
        /* Master writes to slave -> Slave RX */
        /* Prepare RX ring buffer */
        uint32_t pm = prv_EnterCritical();
        drv->rx_head = 0U;
        drv->rx_tail = 0U;
        prv_ExitCritical(pm);

        drv->slave_cb(I2C_EV_RX_REQUEST, NULL, 0, drv->slave_cb_arg);

        /* Start receiving data */
        prv_StartSlaveRx(drv);
    }
}

#if !I2C_DRV_USE_DMA
/* Slave TX complete callback (IT mode) */
void HAL_I2C_SlaveTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL || !drv->is_slave_mode || drv->slave_cb == NULL)
    {
        return;
    }

    drv->slave_cb(I2C_EV_TX_DONE, NULL, 0, drv->slave_cb_arg);
}

/* Slave RX complete callback (IT mode) */
void HAL_I2C_SlaveRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL || !drv->is_slave_mode || drv->slave_cb == NULL)
    {
        return;
    }

    /* The HAL has received data into the buffer. For IT mode with sequential receive,
     * the data is in the buffer we provided. We need to copy it to our ring buffer.
     * Note: In HAL I2C slave sequential receive, the buffer is filled incrementally.
     * The callback is called when the requested number of bytes is received.
     * We use a static buffer approach - the ring buffer IS the receive buffer.
     */

    /* For simplicity, we assume the entire ring buffer was filled or a chunk was received.
     * The actual number of bytes received is tracked by HAL. We'll use the HAL's XferCount.
     * However, since we use the ring buffer directly, we need to know how many bytes arrived.
     * 
     * In sequential mode with I2C_NEXT_FRAME, the callback fires when the buffer is full.
     * We'll process all available data in the ring buffer.
     */

    /* Note: The HAL uses the buffer we passed (drv->rx_ring) directly.
     * The number of bytes received is hi2c->XferSize - hi2c->XferCount.
     * But since we use the ring buffer as the direct target, the data is already there.
     * We just need to advance rx_head by the number of bytes received.
     * 
     * However, the HAL I2C slave sequential API is a bit tricky. Let's use a simpler approach:
     * We'll receive into a temporary buffer and copy to ring, or use the ring directly
     * and track position via XferCount.
     */

    uint16_t received = (uint16_t)(drv->hi2c->XferSize - drv->hi2c->XferCount);
    if (received > 0)
    {
        /* Advance ring buffer head by received count */
        uint32_t pm = prv_EnterCritical();
        drv->rx_head = (uint16_t)((drv->rx_head + received) % I2C_DRV_RX_RING_SIZE);
        prv_ExitCritical(pm);

        /* Notify user */
        drv->slave_cb(I2C_EV_RX_DONE, &drv->rx_ring[drv->rx_tail], received, drv->slave_cb_arg);
    }

    /* Restart receive if still in slave mode */
    if (drv->is_slave_mode)
    {
        prv_StartSlaveRx(drv);
    }
}
#endif /* !I2C_DRV_USE_DMA */

/* Listen complete callback - re-enable listen mode if still in slave mode */
void HAL_I2C_ListenCpltCallback(I2C_HandleTypeDef *hi2c)
{
    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL || !drv->is_slave_mode)
    {
        return;
    }

    /* Notify user listen mode ended */
    if (drv->slave_cb != NULL)
    {
        drv->slave_cb(I2C_EV_LISTEN_DONE, NULL, 0, drv->slave_cb_arg);
    }

    /* Re-enable listen mode */
    HAL_I2C_EnableListen_IT(drv->hi2c);
}

/* ========================================================================= */
/* Utility & Stats Stubs (to be fully implemented in later tasks)            */
/* ========================================================================= */

void I2C_Drv_Recover(I2C_DrvHandle_t *drv)
{
    if (drv == NULL || drv->hi2c == NULL)
    {
        return;
    }

    /* Abort any ongoing transfer */
    HAL_I2C_Master_Abort_IT(drv->hi2c, 0);

    /* Clear flags */
    __HAL_I2C_CLEAR_FLAG(drv->hi2c, I2C_FLAG_BERR | I2C_FLAG_ARLO | I2C_FLAG_OVR | I2C_FLAG_AF);

    /* Reset state */
    uint32_t pm = prv_EnterCritical();
    drv->tx_busy = false;
    drv->need_recover = false;
    drv->stats.recoveries++;
    prv_ExitCritical(pm);

    /* Re-enable peripheral */
    __HAL_I2C_ENABLE(drv->hi2c);
}

void I2C_Drv_FlushRx(I2C_DrvHandle_t *drv)
{
    if (drv == NULL)
    {
        return;
    }

    uint32_t pm = prv_EnterCritical();
    drv->rx_head = 0U;
    drv->rx_tail = 0U;
    prv_ExitCritical(pm);
}

uint16_t I2C_Drv_RxAvailable(const I2C_DrvHandle_t *drv)
{
    if (drv == NULL)
    {
        return 0U;
    }

    if (drv->rx_head >= drv->rx_tail)
    {
        return (uint16_t)(drv->rx_head - drv->rx_tail);
    }
    return (uint16_t)(I2C_DRV_RX_RING_SIZE - drv->rx_tail + drv->rx_head);
}

uint16_t I2C_Drv_Read(I2C_DrvHandle_t *drv, uint8_t *dst, uint16_t max_len)
{
    if (drv == NULL || dst == NULL || max_len == 0U)
    {
        return 0U;
    }

    uint16_t count = 0U;
    uint32_t pm = prv_EnterCritical();
    while (count < max_len && drv->rx_tail != drv->rx_head)
    {
        dst[count++] = drv->rx_ring[drv->rx_tail];
        drv->rx_tail = (uint16_t)((drv->rx_tail + 1U) % I2C_DRV_RX_RING_SIZE);
    }
    prv_ExitCritical(pm);

    return count;
}

void I2C_Drv_GetStats(const I2C_DrvHandle_t *drv, I2C_DrvStats_t *out_stats)
{
    if (drv == NULL || out_stats == NULL)
    {
        return;
    }

    uint32_t pm = prv_EnterCritical();
    *out_stats = drv->stats;
    prv_ExitCritical(pm);
}

bool I2C_Drv_Slave_Transmit(I2C_DrvHandle_t *drv, const uint8_t *data, uint16_t len)
{
    if (drv == NULL || drv->hi2c == NULL || data == NULL || len == 0U || !drv->is_slave_mode)
    {
        return false;
    }

    /* Start slave transmit */
    prv_StartSlaveTx(drv, data, len);
    return true;
}

#if I2C_DRV_USE_DMA
void I2C_Drv_DMA_RX_IRQHandler(I2C_DrvHandle_t *drv)
{
    if (drv == NULL || drv->hi2c == NULL || drv->hi2c->hdmarx == NULL)
    {
        return;
    }
    HAL_DMA_IRQHandler(drv->hi2c->hdmarx);
}

void I2C_Drv_DMA_TX_IRQHandler(I2C_DrvHandle_t *drv)
{
    if (drv == NULL || drv->hi2c == NULL || drv->hi2c->hdmatx == NULL)
    {
        return;
    }
    HAL_DMA_IRQHandler(drv->hi2c->hdmatx);
}

/* DMA RX complete callback - called by HAL when circular DMA RX transfer completes */
void HAL_I2CEx_MasterRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    /* Not used in this implementation - using standard HAL callbacks instead */
    (void)hi2c;
}

/* DMA RX half-complete callback - for circular buffer management */
void HAL_I2CEx_MasterRxHalfCpltCallback(I2C_HandleTypeDef *hi2c)
{
    /* Not used in this implementation */
    (void)hi2c;
}

/* Override for master RX completion when using DMA circular mode */
void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL)
    {
        return;
    }

    /* For DMA circular mode, compute how many bytes were received */
    if (drv->hi2c->hdmarx != NULL)
    {
        uint32_t ndtr = drv->hi2c->hdmarx->Instance->NDTR;
        uint16_t current_idx = (uint16_t)(I2C_DRV_RX_RING_SIZE - ndtr);
        uint16_t received = 0;

        if (current_idx >= drv->dma_last_idx)
        {
            received = current_idx - drv->dma_last_idx;
        }
        else
        {
            received = I2C_DRV_RX_RING_SIZE - drv->dma_last_idx + current_idx;
        }

        if (received > 0)
        {
            uint32_t pm = prv_EnterCritical();
            drv->rx_head = current_idx;
            drv->stats.rx_bytes += received;
            drv->tx_busy = false;
            drv->dma_last_idx = current_idx;
            prv_ExitCritical(pm);

            /* Dequeue completed transfer */
            if (!prv_MqIsEmpty(drv))
            {
                I2C_MasterXfer_t *xfer = &drv->mq[drv->mq_tail];
                drv->mq_tail = prv_MqNext(drv->mq_tail);
                if (xfer->callback != NULL)
                {
                    xfer->callback(true, xfer->cb_arg);
                }
            }
        }
    }
    else
    {
        /* Fallback to IT mode handling */
        prv_MasterRxComplete(hi2c);
    }
}

/* Override for master TX completion when using DMA */
void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL)
    {
        return;
    }

    if (drv->hi2c->hdmatx != NULL)
    {
        uint32_t pm = prv_EnterCritical();
        if (!prv_MqIsEmpty(drv))
        {
            I2C_MasterXfer_t *xfer = &drv->mq[drv->mq_tail];
            drv->stats.tx_bytes += xfer->tx_len;
            drv->tx_busy = false;
            drv->mq_tail = prv_MqNext(drv->mq_tail);
            prv_ExitCritical(pm);

            if (xfer->callback != NULL)
            {
                xfer->callback(true, xfer->cb_arg);
            }
        }
        else
        {
            drv->tx_busy = false;
            prv_ExitCritical(pm);
        }
    }
    else
    {
        /* Fallback to IT mode handling */
        prv_MasterTxComplete(hi2c);
    }
}

/* Override for Mem RX completion when using DMA */
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    HAL_I2C_MasterRxCpltCallback(hi2c);
}

/* Override for Mem TX completion when using DMA */
void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    HAL_I2C_MasterTxCpltCallback(hi2c);
}

/* Slave DMA callbacks */
void HAL_I2C_SlaveTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL || !drv->is_slave_mode || drv->slave_cb == NULL)
    {
        return;
    }

    if (drv->hi2c->hdmatx != NULL)
    {
        drv->slave_cb(I2C_EV_TX_DONE, NULL, 0, drv->slave_cb_arg);
    }
    else
    {
        /* Already handled in non-DMA version */
    }
}

void HAL_I2C_SlaveRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    I2C_DrvHandle_t *drv = prv_FindDrv(hi2c);
    if (drv == NULL || !drv->is_slave_mode || drv->slave_cb == NULL)
    {
        return;
    }

    if (drv->hi2c->hdmarx != NULL)
    {
        uint32_t ndtr = drv->hi2c->hdmarx->Instance->NDTR;
        uint16_t current_idx = (uint16_t)(I2C_DRV_RX_RING_SIZE - ndtr);
        uint16_t received = 0;

        if (current_idx >= drv->dma_last_idx)
        {
            received = current_idx - drv->dma_last_idx;
        }
        else
        {
            received = I2C_DRV_RX_RING_SIZE - drv->dma_last_idx + current_idx;
        }

        if (received > 0)
        {
            uint32_t pm = prv_EnterCritical();
            drv->rx_head = current_idx;
            drv->stats.rx_bytes += received;
            drv->dma_last_idx = current_idx;
            prv_ExitCritical(pm);

            drv->slave_cb(I2C_EV_RX_DONE, &drv->rx_ring[drv->rx_tail], received, drv->slave_cb_arg);
        }

        /* Restart receive if still in slave mode */
        if (drv->is_slave_mode)
        {
            prv_StartSlaveRx(drv);
        }
    }
    else
    {
        /* Already handled in non-DMA version */
    }
}

#endif /* I2C_DRV_USE_DMA */