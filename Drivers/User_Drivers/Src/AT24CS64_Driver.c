#include "AT24CS64_Driver.h"
#include <string.h>

static void at24_write_page_complete(bool ok, void *arg);
static void at24_verify_complete(bool ok, void *arg);
static void at24_erase_page_complete(bool ok, void *arg);
static void at24_erase_verify_complete(bool ok, void *arg);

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

static void at24_write_page_complete(bool ok, void *arg)
{
    AT24_Handle_t *dev = (AT24_Handle_t *)arg;
    
    if (!ok) {
        dev->operation_pending = false;
        if (dev->user_callback) dev->user_callback(AT24_ERR_TIMEOUT, dev->user_arg);
        return;
    }
    
    /* Check if write verification needed */
    if (dev->verify_after_write && !dev->is_erase_op) {
        /* Queue read-back verification */
        bool rv = I2C_Drv_Master_MemRead(&dev->i2c_drv, AT24_I2C_ADDR_WRITE, 
                                         dev->current_mem_addr - dev->verify_buffer[0], 2,
                                         dev->verify_buffer, dev->verify_buffer[0],
                                         at24_verify_complete, dev);
        if (!rv) {
            dev->operation_pending = false;
            if (dev->user_callback) dev->user_callback(AT24_ERR_TIMEOUT, dev->user_arg);
        }
        return;
    }
    
    /* More data to write? */
    if (dev->remaining_len > 0) {
        uint16_t chunk = (dev->remaining_len > AT24_PAGE_SIZE) ? AT24_PAGE_SIZE : dev->remaining_len;
        /* Align to page boundary if needed */
        uint16_t page_remaining = AT24_PAGE_SIZE - (dev->current_mem_addr % AT24_PAGE_SIZE);
        if (chunk > page_remaining) chunk = page_remaining;
        
        bool rv = I2C_Drv_Master_MemWrite(&dev->i2c_drv, AT24_I2C_ADDR_WRITE,
                                          dev->current_mem_addr, 2,
                                          dev->write_src, chunk,
                                          at24_write_page_complete, dev);
        if (!rv) {
            dev->operation_pending = false;
            if (dev->user_callback) dev->user_callback(AT24_ERR_TIMEOUT, dev->user_arg);
            return;
        }
        dev->current_mem_addr += chunk;
        dev->write_src += chunk;
        dev->remaining_len -= chunk;
        dev->verify_buffer[0] = chunk;  // Store chunk size for verification
        return;
    }
    
    /* All done */
    dev->operation_pending = false;
    if (dev->user_callback) dev->user_callback(AT24_OK, dev->user_arg);
}

static void at24_verify_complete(bool ok, void *arg)
{
    AT24_Handle_t *dev = (AT24_Handle_t *)arg;
    uint16_t chunk = dev->verify_buffer[0];
    
    if (!ok || memcmp(dev->verify_buffer, dev->write_src - chunk, chunk) != 0) {
        dev->operation_pending = false;
        if (dev->user_callback) dev->user_callback(AT24_ERR_VERIFY_FAILED, dev->user_arg);
        return;
    }
    
    /* Continue with next chunk or finish */
    at24_write_page_complete(true, dev);
}

bool AT24_Write(AT24_Handle_t *dev, uint16_t mem_addr, const uint8_t *data, uint16_t len, AT24_Callback_t cb, void *arg)
{
    if (!dev || !data || len == 0) return false;
    if (mem_addr + len > AT24_CAPACITY) return false;
    if (dev->operation_pending) return false;
    if (dev->wp_pin_enabled && AT24_IsWriteProtected(dev)) return false;
    
    dev->operation_pending = true;
    dev->current_mem_addr = mem_addr;
    dev->remaining_len = len;
    dev->write_src = data;
    dev->read_dst = NULL;
    dev->user_callback = cb;
    dev->user_arg = arg;
    dev->is_erase_op = false;
    
    /* Calculate first chunk (to page boundary) */
    uint16_t page_remaining = AT24_PAGE_SIZE - (mem_addr % AT24_PAGE_SIZE);
    uint16_t chunk = (len < page_remaining) ? len : page_remaining;
    dev->verify_buffer[0] = chunk;
    
    bool ok = I2C_Drv_Master_MemWrite(&dev->i2c_drv, AT24_I2C_ADDR_WRITE,
                                      mem_addr, 2, data, chunk,
                                      at24_write_page_complete, dev);
    if (!ok) {
        dev->operation_pending = false;
        return false;
    }
    
    dev->current_mem_addr += chunk;
    dev->write_src += chunk;
    dev->remaining_len -= chunk;
    return true;
}

/* Static erase buffer (one page of 0xFF) */
static uint8_t at24_erase_page[AT24_PAGE_SIZE];

/* Erase operation: page write complete callback */
static void at24_erase_page_complete(bool ok, void *arg)
{
    AT24_Handle_t *dev = (AT24_Handle_t *)arg;
    
    if (!ok) {
        dev->operation_pending = false;
        if (dev->user_callback) dev->user_callback(AT24_ERR_TIMEOUT, dev->user_arg);
        return;
    }
    
    if (dev->verify_after_write) {
        bool rv = I2C_Drv_Master_MemRead(&dev->i2c_drv, AT24_I2C_ADDR_WRITE,
                                         dev->current_mem_addr - AT24_PAGE_SIZE, 2,
                                         dev->verify_buffer, AT24_PAGE_SIZE,
                                         at24_erase_verify_complete, dev);
        if (!rv) {
            dev->operation_pending = false;
            if (dev->user_callback) dev->user_callback(AT24_ERR_TIMEOUT, dev->user_arg);
        }
        return;
    }
    
    if (dev->remaining_len > 0) {
        bool rv = I2C_Drv_Master_MemWrite(&dev->i2c_drv, AT24_I2C_ADDR_WRITE,
                                          dev->current_mem_addr, 2,
                                          at24_erase_page, AT24_PAGE_SIZE,
                                          at24_erase_page_complete, dev);
        if (!rv) {
            dev->operation_pending = false;
            if (dev->user_callback) dev->user_callback(AT24_ERR_TIMEOUT, dev->user_arg);
            return;
        }
        dev->current_mem_addr += AT24_PAGE_SIZE;
        dev->remaining_len -= AT24_PAGE_SIZE;
        return;
    }
    
    dev->operation_pending = false;
    if (dev->user_callback) dev->user_callback(AT24_OK, dev->user_arg);
}

/* Erase operation: verify complete callback */
static void at24_erase_verify_complete(bool ok, void *arg)
{
    AT24_Handle_t *dev = (AT24_Handle_t *)arg;
    
    if (!ok) {
        dev->operation_pending = false;
        if (dev->user_callback) dev->user_callback(AT24_ERR_TIMEOUT, dev->user_arg);
        return;
    }
    
    for (uint16_t i = 0; i < AT24_PAGE_SIZE; i++) {
        if (dev->verify_buffer[i] != 0xFF) {
            dev->operation_pending = false;
            if (dev->user_callback) dev->user_callback(AT24_ERR_VERIFY_FAILED, dev->user_arg);
            return;
        }
    }
    
    at24_erase_page_complete(true, dev);
}

bool AT24_EraseAll(AT24_Handle_t *dev, AT24_Callback_t cb, void *arg)
{
    if (!dev) return false;
    if (dev->operation_pending) return false;
    if (dev->wp_pin_enabled && AT24_IsWriteProtected(dev)) return false;
    
    /* Prepare erase pattern */
    memset(at24_erase_page, 0xFF, AT24_PAGE_SIZE);
    
    dev->operation_pending = true;
    dev->current_mem_addr = 0;
    dev->remaining_len = AT24_CAPACITY;
    dev->write_src = at24_erase_page;
    dev->user_callback = cb;
    dev->user_arg = arg;
    dev->is_erase_op = true;
    
    bool ok = I2C_Drv_Master_MemWrite(&dev->i2c_drv, AT24_I2C_ADDR_WRITE,
                                      0, 2, at24_erase_page, AT24_PAGE_SIZE,
                                      at24_erase_page_complete, dev);
    if (!ok) {
        dev->operation_pending = false;
        return false;
    }
    
    dev->current_mem_addr += AT24_PAGE_SIZE;
    dev->remaining_len -= AT24_PAGE_SIZE;
    return true;
}
