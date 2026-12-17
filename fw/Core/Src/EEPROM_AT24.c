#include "EEPROM_AT24.h"
#include <string.h>

static void eeprom_at24_write_page_complete(bool ok, void *arg);
static void eeprom_at24_verify_complete(bool ok, void *arg);
static void eeprom_at24_erase_page_complete(bool ok, void *arg);
static void eeprom_at24_erase_verify_complete(bool ok, void *arg);

/* Static erase buffer (one page of 0xFF) */
static uint8_t eeprom_at24_erase_page[EEPROM_AT24_PAGE_SIZE];

bool EEPROM_AT24_Init(EEPROM_AT24_Handle_t *dev, I2C_HandleTypeDef *hi2c, bool verify_after_write)
{
    if (!dev || !hi2c) return false;
    
    memset(dev, 0, sizeof(*dev));
    dev->verify_after_write = verify_after_write;
    dev->wp_pin_enabled = false;
    
    if (!I2C_Drv_Init(&dev->i2c_drv, hi2c)) return false;
    if (!I2C_Drv_SetSpeed(&dev->i2c_drv, I2C_SPEED_STANDARD)) return false;
    
    return true;
}

bool EEPROM_AT24_InitWithWP(EEPROM_AT24_Handle_t *dev, I2C_HandleTypeDef *hi2c, bool verify_after_write,
                            GPIO_TypeDef *wp_port, uint16_t wp_pin)
{
    if (!EEPROM_AT24_Init(dev, hi2c, verify_after_write)) return false;
    
    dev->wp_pin_enabled = true;
    dev->wp_port = wp_port;
    dev->wp_pin = wp_pin;
    /* Default: write enabled (WP low) */
    HAL_GPIO_WritePin(wp_port, wp_pin, GPIO_PIN_RESET);
    
    return true;
}

void EEPROM_AT24_DeInit(EEPROM_AT24_Handle_t *dev)
{
    if (!dev) return;
    I2C_Drv_DeInit(&dev->i2c_drv);
    dev->wp_pin_enabled = false;
}

void EEPROM_AT24_Process(EEPROM_AT24_Handle_t *dev)
{
    if (!dev) return;
    I2C_Drv_Process(&dev->i2c_drv);
}

void EEPROM_AT24_SetWriteProtect(EEPROM_AT24_Handle_t *dev, bool protect)
{
    if (!dev || !dev->wp_pin_enabled) return;
    HAL_GPIO_WritePin(dev->wp_port, dev->wp_pin, protect ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

bool EEPROM_AT24_IsWriteProtected(const EEPROM_AT24_Handle_t *dev)
{
    if (!dev || !dev->wp_pin_enabled) return false;
    return HAL_GPIO_ReadPin(dev->wp_port, dev->wp_pin) == GPIO_PIN_SET;
}

uint16_t EEPROM_AT24_GetCapacity(void) { return EEPROM_AT24_CAPACITY; }
uint16_t EEPROM_AT24_GetPageSize(void) { return EEPROM_AT24_PAGE_SIZE; }

static void eeprom_at24_read_complete(bool ok, void *arg)
{
    EEPROM_AT24_Handle_t *dev = (EEPROM_AT24_Handle_t *)arg;
    dev->operation_pending = false;
    if (dev->user_callback) dev->user_callback(ok ? EEPROM_AT24_OK : EEPROM_AT24_ERR_TIMEOUT, dev->user_arg);
}

bool EEPROM_AT24_Read(EEPROM_AT24_Handle_t *dev, uint16_t mem_addr, uint8_t *data, uint16_t len, EEPROM_AT24_Callback_t cb, void *arg)
{
    if (!dev || !data || len == 0) return false;
    if (mem_addr + len > EEPROM_AT24_CAPACITY) return false;
    if (dev->operation_pending) return false;  // Reject concurrent operations
    /* Read AT24'te WP pininden bağımsızdır (yalnız yazma/erase kilitlenir). */
    
    dev->operation_pending = true;
    dev->read_dst = data;
    dev->user_callback = cb;
    dev->user_arg = arg;
    
    bool ok = I2C_Drv_Master_MemRead(&dev->i2c_drv, EEPROM_AT24_I2C_ADDR_WRITE, mem_addr, 2, data, len, eeprom_at24_read_complete, dev);
    if (!ok) {
        dev->operation_pending = false;
        return false;
    }
    return true;
}

static void eeprom_at24_write_page_complete(bool ok, void *arg)
{
    EEPROM_AT24_Handle_t *dev = (EEPROM_AT24_Handle_t *)arg;
    
    if (!ok) {
        dev->operation_pending = false;
        if (dev->user_callback) dev->user_callback(EEPROM_AT24_ERR_TIMEOUT, dev->user_arg);
        return;
    }
    
    /* Check if write verification needed (doğrulama okuması zaten yapıldıysa tekrar kuyruklama) */
    if (dev->verify_after_write && !dev->is_erase_op && !dev->verify_phase) {
        dev->verify_phase = true;
        uint16_t vlen = dev->verify_len;
        uint16_t vaddr = (uint16_t)(dev->current_mem_addr - vlen);
        /* Queue read-back verification */
        bool rv = I2C_Drv_Master_MemRead(&dev->i2c_drv, EEPROM_AT24_I2C_ADDR_WRITE, 
                                         vaddr, 2,
                                         dev->verify_buffer, vlen,
                                         eeprom_at24_verify_complete, dev);
        if (!rv) {
            dev->verify_phase = false;
            dev->operation_pending = false;
            if (dev->user_callback) dev->user_callback(EEPROM_AT24_ERR_TIMEOUT, dev->user_arg);
        }
        return;
    }
    dev->verify_phase = false;
    
    /* More data to write? */
    if (dev->remaining_len > 0) {
        uint16_t chunk = (dev->remaining_len > EEPROM_AT24_PAGE_SIZE) ? EEPROM_AT24_PAGE_SIZE : dev->remaining_len;
        /* Align to page boundary if needed */
        uint16_t page_remaining = EEPROM_AT24_PAGE_SIZE - (dev->current_mem_addr % EEPROM_AT24_PAGE_SIZE);
        if (chunk > page_remaining) chunk = page_remaining;
        
        bool rv = I2C_Drv_Master_MemWrite(&dev->i2c_drv, EEPROM_AT24_I2C_ADDR_WRITE,
                                          dev->current_mem_addr, 2,
                                          dev->write_src, chunk,
                                          eeprom_at24_write_page_complete, dev);
        if (!rv) {
            dev->operation_pending = false;
            if (dev->user_callback) dev->user_callback(EEPROM_AT24_ERR_TIMEOUT, dev->user_arg);
            return;
        }
        dev->current_mem_addr += chunk;
        dev->write_src += chunk;
        dev->remaining_len -= chunk;
        dev->verify_len = chunk;  // Store chunk size for verification
        return;
    }
    
    /* All done */
    dev->operation_pending = false;
    if (dev->user_callback) dev->user_callback(EEPROM_AT24_OK, dev->user_arg);
}

static void eeprom_at24_verify_complete(bool ok, void *arg)
{
    EEPROM_AT24_Handle_t *dev = (EEPROM_AT24_Handle_t *)arg;
    uint16_t chunk = dev->verify_len;
    
    if (!ok || chunk == 0U || memcmp(dev->verify_buffer, dev->write_src - chunk, chunk) != 0) {
        dev->verify_phase = false;
        dev->operation_pending = false;
        if (dev->user_callback) dev->user_callback(EEPROM_AT24_ERR_VERIFY_FAILED, dev->user_arg);
        return;
    }
    
    /* Continue with next chunk or finish; verify_phase=true iken write_page_complete
     * doğrulama dalına tekrar girmez. */
    eeprom_at24_write_page_complete(true, dev);
}

bool EEPROM_AT24_Write(EEPROM_AT24_Handle_t *dev, uint16_t mem_addr, const uint8_t *data, uint16_t len, EEPROM_AT24_Callback_t cb, void *arg)
{
    if (!dev || !data || len == 0) return false;
    if (mem_addr + len > EEPROM_AT24_CAPACITY) return false;
    if (dev->operation_pending) return false;
    if (dev->wp_pin_enabled && EEPROM_AT24_IsWriteProtected(dev)) return false;
    
    dev->operation_pending = true;
    dev->current_mem_addr = mem_addr;
    dev->remaining_len = len;
    dev->write_src = data;
    dev->read_dst = NULL;
    dev->user_callback = cb;
    dev->user_arg = arg;
    dev->is_erase_op = false;
    dev->verify_phase = false;
    
    /* Calculate first chunk (to page boundary) */
    uint16_t page_remaining = EEPROM_AT24_PAGE_SIZE - (mem_addr % EEPROM_AT24_PAGE_SIZE);
    uint16_t chunk = (len < page_remaining) ? len : page_remaining;
    dev->verify_len = chunk;
    
    bool ok = I2C_Drv_Master_MemWrite(&dev->i2c_drv, EEPROM_AT24_I2C_ADDR_WRITE,
                                      mem_addr, 2, data, chunk,
                                      eeprom_at24_write_page_complete, dev);
    if (!ok) {
        dev->operation_pending = false;
        return false;
    }
    
    dev->current_mem_addr += chunk;
    dev->write_src += chunk;
    dev->remaining_len -= chunk;
    return true;
}

/* Erase operation: page write complete callback */
static void eeprom_at24_erase_page_complete(bool ok, void *arg)
{
    EEPROM_AT24_Handle_t *dev = (EEPROM_AT24_Handle_t *)arg;
    
    if (!ok) {
        dev->operation_pending = false;
        if (dev->user_callback) dev->user_callback(EEPROM_AT24_ERR_TIMEOUT, dev->user_arg);
        return;
    }
    
    if (dev->verify_after_write && !dev->verify_phase) {
        dev->verify_phase = true;
        bool rv = I2C_Drv_Master_MemRead(&dev->i2c_drv, EEPROM_AT24_I2C_ADDR_WRITE,
                                         (uint16_t)(dev->current_mem_addr - EEPROM_AT24_PAGE_SIZE), 2,
                                         dev->verify_buffer, EEPROM_AT24_PAGE_SIZE,
                                         eeprom_at24_erase_verify_complete, dev);
        if (!rv) {
            dev->verify_phase = false;
            dev->operation_pending = false;
            if (dev->user_callback) dev->user_callback(EEPROM_AT24_ERR_TIMEOUT, dev->user_arg);
        }
        return;
    }
    dev->verify_phase = false;
    
    if (dev->remaining_len > 0) {
        bool rv = I2C_Drv_Master_MemWrite(&dev->i2c_drv, EEPROM_AT24_I2C_ADDR_WRITE,
                                          dev->current_mem_addr, 2,
                                          eeprom_at24_erase_page, EEPROM_AT24_PAGE_SIZE,
                                          eeprom_at24_erase_page_complete, dev);
        if (!rv) {
            dev->operation_pending = false;
            if (dev->user_callback) dev->user_callback(EEPROM_AT24_ERR_TIMEOUT, dev->user_arg);
            return;
        }
        dev->current_mem_addr += EEPROM_AT24_PAGE_SIZE;
        dev->remaining_len -= EEPROM_AT24_PAGE_SIZE;
        return;
    }
    
    dev->operation_pending = false;
    if (dev->user_callback) dev->user_callback(EEPROM_AT24_OK, dev->user_arg);
}

/* Erase operation: verify complete callback */
static void eeprom_at24_erase_verify_complete(bool ok, void *arg)
{
    EEPROM_AT24_Handle_t *dev = (EEPROM_AT24_Handle_t *)arg;
    
    if (!ok) {
        dev->verify_phase = false;
        dev->operation_pending = false;
        if (dev->user_callback) dev->user_callback(EEPROM_AT24_ERR_TIMEOUT, dev->user_arg);
        return;
    }
    
    for (uint16_t i = 0; i < EEPROM_AT24_PAGE_SIZE; i++) {
        if (dev->verify_buffer[i] != 0xFF) {
            dev->verify_phase = false;
            dev->operation_pending = false;
            if (dev->user_callback) dev->user_callback(EEPROM_AT24_ERR_VERIFY_FAILED, dev->user_arg);
            return;
        }
    }
    
    /* verify_phase=true: erase_page_complete doğrulamayı tekrar kuyruklamaz */
    eeprom_at24_erase_page_complete(true, dev);
}

bool EEPROM_AT24_EraseAll(EEPROM_AT24_Handle_t *dev, EEPROM_AT24_Callback_t cb, void *arg)
{
    if (!dev) return false;
    if (dev->operation_pending) return false;
    if (dev->wp_pin_enabled && EEPROM_AT24_IsWriteProtected(dev)) return false;
    
    /* Prepare erase pattern */
    memset(eeprom_at24_erase_page, 0xFF, EEPROM_AT24_PAGE_SIZE);
    
    dev->operation_pending = true;
    dev->current_mem_addr = 0;
    dev->remaining_len = EEPROM_AT24_CAPACITY;
    dev->write_src = eeprom_at24_erase_page;
    dev->user_callback = cb;
    dev->user_arg = arg;
    dev->is_erase_op = true;
    dev->verify_phase = false;
    
    bool ok = I2C_Drv_Master_MemWrite(&dev->i2c_drv, EEPROM_AT24_I2C_ADDR_WRITE,
                                      0, 2, eeprom_at24_erase_page, EEPROM_AT24_PAGE_SIZE,
                                      eeprom_at24_erase_page_complete, dev);
    if (!ok) {
        dev->operation_pending = false;
        return false;
    }
    
    dev->current_mem_addr += EEPROM_AT24_PAGE_SIZE;
    dev->remaining_len -= EEPROM_AT24_PAGE_SIZE;
    return true;
}