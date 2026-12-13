#include "AT24CS64_Driver.h"
#include <string.h>

static void at24_i2c_callback(bool ok, void *arg);  // Forward declaration

bool AT24_Init(AT24_Handle_t *dev, I2C_HandleTypeDef *hi2c, bool verify_after_write)
{
    if (!dev || !hi2c) return false;
    
    memset(dev, 0, sizeof(*dev));
    dev->verify_after_write = verify_after_write;
    dev->wp_pin_enabled = false;
    
    if (!I2C_Drv_Init(&dev->i2c_drv, hi2c)) return false;
    if (!I2C_Drv_SetSpeed(&dev->i2c_drv, I2C_SPEED_STANDARD)) return false;
    
    return true;
}

bool AT24_InitWithWP(AT24_Handle_t *dev, I2C_HandleTypeDef *hi2c, bool verify_after_write,
                     GPIO_TypeDef *wp_port, uint16_t wp_pin)
{
    if (!AT24_Init(dev, hi2c, verify_after_write)) return false;
    
    dev->wp_pin_enabled = true;
    dev->wp_port = wp_port;
    dev->wp_pin = wp_pin;
    /* Default: write enabled (WP low) */
    HAL_GPIO_WritePin(wp_port, wp_pin, GPIO_PIN_RESET);
    
    return true;
}

void AT24_DeInit(AT24_Handle_t *dev)
{
    if (!dev) return;
    I2C_Drv_DeInit(&dev->i2c_drv);
    dev->wp_pin_enabled = false;
}

void AT24_Process(AT24_Handle_t *dev)
{
    if (!dev) return;
    I2C_Drv_Process(&dev->i2c_drv);
}

void AT24_SetWriteProtect(AT24_Handle_t *dev, bool protect)
{
    if (!dev || !dev->wp_pin_enabled) return;
    HAL_GPIO_WritePin(dev->wp_port, dev->wp_pin, protect ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

bool AT24_IsWriteProtected(const AT24_Handle_t *dev)
{
    if (!dev || !dev->wp_pin_enabled) return false;
    return HAL_GPIO_ReadPin(dev->wp_port, dev->wp_pin) == GPIO_PIN_SET;
}

uint16_t AT24_GetCapacity(void) { return AT24_CAPACITY; }
uint16_t AT24_GetPageSize(void) { return AT24_PAGE_SIZE; }

static void at24_read_complete(bool ok, void *arg)
{
    AT24_Handle_t *dev = (AT24_Handle_t *)arg;
    dev->operation_pending = false;
    if (dev->user_callback) dev->user_callback(ok ? AT24_OK : AT24_ERR_TIMEOUT, dev->user_arg);
}

bool AT24_Read(AT24_Handle_t *dev, uint16_t mem_addr, uint8_t *data, uint16_t len, AT24_Callback_t cb, void *arg)
{
    if (!dev || !data || len == 0) return false;
    if (mem_addr + len > AT24_CAPACITY) return false;
    if (dev->operation_pending) return false;  // Reject concurrent operations
    if (dev->wp_pin_enabled && AT24_IsWriteProtected(dev)) return false;  // Read allowed even when WP
    
    dev->operation_pending = true;
    dev->read_dst = data;
    dev->user_callback = cb;
    dev->user_arg = arg;
    
    bool ok = I2C_Drv_Master_MemRead(&dev->i2c_drv, AT24_I2C_ADDR_WRITE, mem_addr, 2, data, len, at24_read_complete, dev);
    if (!ok) {
        dev->operation_pending = false;
        return false;
    }
    return true;
}
