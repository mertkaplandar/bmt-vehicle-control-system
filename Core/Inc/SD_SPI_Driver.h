#ifndef SD_SPI_DRV_H
#define SD_SPI_DRV_H

#include "SPI_Driver.h"
#include <stdint.h>
#include <stdbool.h>

#define SD_SECTOR_SIZE          512U
#define SD_INIT_TIMEOUT_MS      2000U
#define SD_OP_TIMEOUT_MS        500U
#define SD_MAX_INIT_RETRIES     1000U

typedef enum { SD_TYPE_UNKNOWN=0, SD_TYPE_SDSC, SD_TYPE_SDHC, SD_TYPE_SDXC } SD_Type_t;

typedef struct {
    uint32_t total_sectors;
    uint64_t capacity_bytes;
    SD_Type_t type;
} SD_Info_t;

typedef struct SD_Handle {
    SpiRaw_Handle_t *spi;
    GPIO_TypeDef    *cd_port;
    uint16_t         cd_pin;
    bool             cd_active_low;
    volatile bool    initialized;
    SD_Type_t        card_type;
    uint32_t         total_sectors;
} SD_Handle_t;

bool SD_Init(SD_Handle_t *sd, SpiRaw_Handle_t *spi,
             GPIO_TypeDef *cd_port, uint16_t cd_pin, bool cd_active_low);
void SD_DeInit(SD_Handle_t *sd);
bool SD_IsPresent(const SD_Handle_t *sd);
bool SD_ReadSector(SD_Handle_t *sd, uint32_t lba, uint8_t *buf);
bool SD_WriteSector(SD_Handle_t *sd, uint32_t lba, const uint8_t *buf);
bool SD_ReadSectors(SD_Handle_t *sd, uint32_t lba, uint8_t *buf, uint32_t count);
bool SD_WriteSectors(SD_Handle_t *sd, uint32_t lba, const uint8_t *buf, uint32_t count);
bool SD_GetInfo(const SD_Handle_t *sd, SD_Info_t *info);

#endif