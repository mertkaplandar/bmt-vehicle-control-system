#ifndef EEPROM_AT24_H
#define EEPROM_AT24_H

#include "I2C_Driver.h"
#include <stdint.h>
#include <stdbool.h>

/* AT24 EEPROM Constants (AT24C32/64/128/256/512 compatible) */
#define EEPROM_AT24_I2C_ADDR_7BIT       0x50U
#define EEPROM_AT24_I2C_ADDR_WRITE      0xA0U  /* 0x50 << 1 | 0 */
#define EEPROM_AT24_I2C_ADDR_READ       0xA1U  /* 0x50 << 1 | 1 */
#define EEPROM_AT24_CAPACITY            8192U   /* AT24CS64 = 64 Kbit = 8 KB */
#define EEPROM_AT24_PAGE_SIZE           32U
#define EEPROM_AT24_MAX_WRITE_TIME_MS   5U

typedef enum {
    EEPROM_AT24_OK = 0,
    EEPROM_AT24_ERR_BUSY,
    EEPROM_AT24_ERR_INVALID_ARG,
    EEPROM_AT24_ERR_I2C_QUEUE_FULL,
    EEPROM_AT24_ERR_WRITE_PROTECTED,
    EEPROM_AT24_ERR_VERIFY_FAILED,
    EEPROM_AT24_ERR_TIMEOUT
} EEPROM_AT24_Status_t;

typedef void (*EEPROM_AT24_Callback_t)(EEPROM_AT24_Status_t status, void *arg);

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
    EEPROM_AT24_Callback_t user_callback;
    void *user_arg;
    uint8_t verify_buffer[EEPROM_AT24_PAGE_SIZE];
    uint16_t verify_len;       /* doğrulanan parça uzunluğu (verify_buffer[0]'dan ayrı) */
    bool verify_phase;         /* doğrulama okuması sürüyor / döngü koruması */
    bool is_erase_op;
} EEPROM_AT24_Handle_t;

/* Init/Deinit */
bool EEPROM_AT24_Init(EEPROM_AT24_Handle_t *dev, I2C_HandleTypeDef *hi2c, bool verify_after_write);
bool EEPROM_AT24_InitWithWP(EEPROM_AT24_Handle_t *dev, I2C_HandleTypeDef *hi2c, bool verify_after_write,
                            GPIO_TypeDef *wp_port, uint16_t wp_pin);
void EEPROM_AT24_DeInit(EEPROM_AT24_Handle_t *dev);

/* Main loop processing */
void EEPROM_AT24_Process(EEPROM_AT24_Handle_t *dev);

/* Core operations (async, callback-based) */
bool EEPROM_AT24_Write(EEPROM_AT24_Handle_t *dev, uint16_t mem_addr, const uint8_t *data, uint16_t len, EEPROM_AT24_Callback_t cb, void *arg);
bool EEPROM_AT24_Read(EEPROM_AT24_Handle_t *dev, uint16_t mem_addr, uint8_t *data, uint16_t len, EEPROM_AT24_Callback_t cb, void *arg);
bool EEPROM_AT24_EraseAll(EEPROM_AT24_Handle_t *dev, EEPROM_AT24_Callback_t cb, void *arg);

/* WP pin control */
void EEPROM_AT24_SetWriteProtect(EEPROM_AT24_Handle_t *dev, bool protect);
bool EEPROM_AT24_IsWriteProtected(const EEPROM_AT24_Handle_t *dev);

/* Utility */
uint16_t EEPROM_AT24_GetCapacity(void);
uint16_t EEPROM_AT24_GetPageSize(void);

#endif /* EEPROM_AT24_H */