#include "../../User_Drivers/Inc/I2C_Driver.h"

#include <string.h>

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
/* HAL Callback Implementations (stubs - to be implemented in later tasks)   */
/* ========================================================================= */

void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    (void)hi2c;
}

void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    (void)hi2c;
}

void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    (void)hi2c;
}

void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    (void)hi2c;
}

void HAL_I2C_SlaveTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    (void)hi2c;
}

void HAL_I2C_SlaveRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    (void)hi2c;
}

void HAL_I2C_AddrCallback(I2C_HandleTypeDef *hi2c, uint8_t TransferDirection, uint16_t AddrMatchCode)
{
    (void)hi2c;
    (void)TransferDirection;
    (void)AddrMatchCode;
}

void HAL_I2C_ListenCpltCallback(I2C_HandleTypeDef *hi2c)
{
    (void)hi2c;
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    (void)hi2c;
}