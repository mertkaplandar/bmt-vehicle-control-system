#ifndef AT24CS64_DRIVER_H
#define AT24CS64_DRIVER_H

#include "I2C_Driver.h"
#include <stdint.h>
#include <stdbool.h>

/* AT24CS64 Constants */
#define AT24_I2C_ADDR_7BIT       0x50U
#define AT24_I2C_ADDR_WRITE      0xA0U  /* 0x50 << 1 | 0 */
#define AT24_I2C_ADDR_READ       0xA1U  /* 0x50 << 1 | 1 */
#define AT24_CAPACITY            8192U
#define AT24_PAGE_SIZE           32U
#define AT24_MAX_WRITE_TIME_MS   5U

typedef enum {
    AT24_OK = 0,
    AT24_ERR_BUSY,
    AT24_ERR_INVALID_ARG,
    AT24_ERR_I2C_QUEUE_FULL,
    AT24_ERR_WRITE_PROTECTED,
    AT24_ERR_VERIFY_FAILED,
    AT24_ERR_TIMEOUT
} AT24_Status_t;

typedef void (*AT24_Callback_t)(AT24_Status_t status, void *arg);

typedef struct {
    I2C_DrvHandle_t i2c_drv;
    bool wp_pin_enabled;
    GPIO_TypeDef *wp_port;
    uint16_t wp_pin;
    bool verify_after_write;
    
    /* Internal state for chained operations */
    volatile bool operation_pending;
    uint16_t current_mem_addr;
    uint16_t remaining_len;
    const uint8_t *write_src;
    uint8_t *read_dst;
    AT24_Callback_t user_callback;
    void *user_arg;
    uint8_t verify_buffer[AT24_PAGE_SIZE];
    bool is_erase_op;
} AT24_Handle_t;

/* Init/Deinit */
bool AT24_Init(AT24_Handle_t *dev, I2C_HandleTypeDef *hi2c, bool verify_after_write);
bool AT24_InitWithWP(AT24_Handle_t *dev, I2C_HandleTypeDef *hi2c, bool verify_after_write,
                     GPIO_TypeDef *wp_port, uint16_t wp_pin);
void AT24_DeInit(AT24_Handle_t *dev);

/* Main loop processing */
void AT24_Process(AT24_Handle_t *dev);

/* Core operations (async, callback-based) */
bool AT24_Write(AT24_Handle_t *dev, uint16_t mem_addr, const uint8_t *data, uint16_t len, AT24_Callback_t cb, void *arg);
bool AT24_Read(AT24_Handle_t *dev, uint16_t mem_addr, uint8_t *data, uint16_t len, AT24_Callback_t cb, void *arg);
bool AT24_EraseAll(AT24_Handle_t *dev, AT24_Callback_t cb, void *arg);

/* WP pin control */
void AT24_SetWriteProtect(AT24_Handle_t *dev, bool protect);
bool AT24_IsWriteProtected(const AT24_Handle_t *dev);

/* Utility */
uint16_t AT24_GetCapacity(void);
uint16_t AT24_GetPageSize(void);

#endif /* AT24CS64_DRIVER_H */