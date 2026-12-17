#include "SD_Tools.h"
#include <string.h>

/* SD SPI Commands */
#define SD_CMD0     0   /* GO_IDLE_STATE */
#define SD_CMD8     8   /* SEND_IF_COND */
#define SD_CMD9     9   /* SEND_CSD */
#define SD_CMD16    16  /* SET_BLOCKLEN */
#define SD_CMD17    17  /* READ_SINGLE_BLOCK */
#define SD_CMD18    18  /* READ_MULTIPLE_BLOCK */
#define SD_CMD24    24  /* WRITE_SINGLE_BLOCK */
#define SD_CMD25    25  /* WRITE_MULTIPLE_BLOCK */
#define SD_CMD55    55  /* APP_CMD */
#define SD_CMD58    58  /* READ_OCR */
#define SD_ACMD41   41  /* SD_SEND_OP_COND (app cmd) */

/* SD Response Types */
#define SD_R1_IDLE_STATE          (1 << 0)
#define SD_R1_ERASE_RESET         (1 << 1)
#define SD_R1_ILLEGAL_COMMAND     (1 << 2)
#define SD_R1_COM_CRC_ERROR       (1 << 3)
#define SD_R1_ERASE_SEQ_ERROR     (1 << 4)
#define SD_R1_ADDRESS_ERROR       (1 << 5)
#define SD_R1_PARAMETER_ERROR     (1 << 6)

/* Data Tokens */
#define SD_TOKEN_START_BLOCK      0xFE
#define SD_TOKEN_START_MULTI_READ 0xFE
#define SD_TOKEN_START_MULTI_WRITE 0xFC
#define SD_TOKEN_STOP_TRAN        0xFD
#define SD_TOKEN_DATA_ACCEPTED    0x05
#define SD_TOKEN_DATA_CRC_ERROR   0x0B
#define SD_TOKEN_DATA_WRITE_ERROR 0x0D

/* Wait for data token timeout (ms) */
#define SD_DATA_TOKEN_TIMEOUT_MS  100U

/* SPI_Driver 2LINES master'da TXRX her iki tamponu da zorunlu tutar; SD bloğu
 * 512 bayt + 2 bayt CRC olduğu için dummy tamponlar bu boyutta. */
#define SD_SPI_DUMMY_SIZE         (SD_SECTOR_SIZE + 2U)
static uint8_t s_spi_dummy_tx[SD_SPI_DUMMY_SIZE];
static uint8_t s_spi_dummy_rx[SD_SPI_DUMMY_SIZE];

/* Private function prototypes */
static uint8_t prv_Crc7(const uint8_t *data, uint32_t len);
static uint16_t prv_Crc16(const uint8_t *data, uint32_t len);
static bool prv_SpiXferBlocking(SD_Handle_t *sd, const uint8_t *tx, uint8_t *rx, uint16_t len, uint32_t timeout_ms);
static bool prv_SendCmd(SD_Handle_t *sd, uint8_t cmd, uint32_t arg, uint8_t *resp, uint8_t resp_len, uint32_t timeout_ms);
static bool prv_WaitDataToken(SD_Handle_t *sd, uint8_t expected_token, uint32_t timeout_ms);
static bool prv_ReadBlock(SD_Handle_t *sd, uint8_t *buf, uint16_t len);
static bool prv_WriteBlock(SD_Handle_t *sd, const uint8_t *buf, uint16_t len, uint8_t token);
static bool prv_ParseCSD(const uint8_t *csd, SD_Info_t *info);

/* CRC7 for command/response */
static uint8_t prv_Crc7(const uint8_t *data, uint32_t len)
{
    uint8_t crc = 0;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++) {
            if (crc & 0x80) {
                crc = (crc << 1) ^ 0x09;
            } else {
                crc <<= 1;
            }
        }
    }
    return (crc << 1) | 0x01; /* CRC7 + end bit */
}

/* CRC16 for data blocks (CCITT) */
static uint16_t prv_Crc16(const uint8_t *data, uint32_t len)
{
    uint16_t crc = 0;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int j = 0; j < 8; j++) {
            if (crc & 0x8000) {
                crc = (crc << 1) ^ 0x1021;
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

/* Blocking SPI transaction using SpiRaw async + wait */
static bool prv_SpiXferBlocking(SD_Handle_t *sd, const uint8_t *tx, uint8_t *rx, uint16_t len, uint32_t timeout_ms)
{
    if (len > SD_SPI_DUMMY_SIZE)
    {
        return false;
    }

    const uint8_t *tx_buf = tx;
    uint8_t *rx_buf = rx;
    if (tx_buf == NULL)
    {
        memset(s_spi_dummy_tx, 0xFF, len); /* MOSI yüksek kalmalı */
        tx_buf = s_spi_dummy_tx;
    }
    if (rx_buf == NULL)
    {
        rx_buf = s_spi_dummy_rx;
    }

    SpiRaw_CsWrite(sd->spi, false); /* CS low */

    bool result = SpiRaw_TransmitReceiveAsync(sd->spi, tx_buf, rx_buf, len, NULL);

    if (!result) {
        SpiRaw_CsWrite(sd->spi, true); /* CS high */
        return false;
    }

    uint32_t start = HAL_GetTick();
    while (SpiRaw_IsBusy(sd->spi)) {
        SpiRaw_Process(sd->spi);
        if (HAL_GetTick() - start >= timeout_ms) {
            SpiRaw_Abort(sd->spi, false);
            SpiRaw_CsWrite(sd->spi, true);
            return false;
        }
    }

    SpiRaw_CsWrite(sd->spi, true); /* CS high */
    return true;
}

/* Send command and receive response */
static bool prv_SendCmd(SD_Handle_t *sd, uint8_t cmd, uint32_t arg, uint8_t *resp, uint8_t resp_len, uint32_t timeout_ms)
{
    uint8_t tx_buf[6];
    uint8_t rx_buf[6];

    /* Build command frame: CMD | ARG[31:24] | ARG[23:16] | ARG[15:8] | ARG[7:0] | CRC7 */
    tx_buf[0] = 0x40 | cmd;                    /* Start bit (0) + Transmission bit (1) + CMD index */
    tx_buf[1] = (uint8_t)(arg >> 24);
    tx_buf[2] = (uint8_t)(arg >> 16);
    tx_buf[3] = (uint8_t)(arg >> 8);
    tx_buf[4] = (uint8_t)(arg);
    tx_buf[5] = prv_Crc7(tx_buf, 5);

    /* Send command */
    if (!prv_SpiXferBlocking(sd, tx_buf, rx_buf, 6, timeout_ms)) {
        return false;
    }

    /* Read response bytes */
    uint8_t dummy = 0xFF;
    uint32_t start = HAL_GetTick();

    /* Wait for non-0xFF response (R1) */
    do {
        if (!prv_SpiXferBlocking(sd, &dummy, resp, 1, 10)) {
            return false;
        }
        if (HAL_GetTick() - start >= timeout_ms) {
            return false;
        }
    } while (*resp == 0xFF);

    /* For R3/R7 (48-bit response), read remaining bytes */
    if (resp_len > 1) {
        for (uint8_t i = 1; i < resp_len; i++) {
            if (!prv_SpiXferBlocking(sd, &dummy, &resp[i], 1, 10)) {
                return false;
            }
        }
    }

    return true;
}

/* Wait for specific data token */
static bool prv_WaitDataToken(SD_Handle_t *sd, uint8_t expected_token, uint32_t timeout_ms)
{
    uint8_t dummy = 0xFF;
    uint8_t token;
    uint32_t start = HAL_GetTick();

    do {
        if (!prv_SpiXferBlocking(sd, &dummy, &token, 1, 10)) {
            return false;
        }
        if (token == expected_token) {
            return true;
        }
        if (HAL_GetTick() - start >= timeout_ms) {
            return false;
        }
    } while (1);
}

/* Read data block with CRC16 verification */
static bool prv_ReadBlock(SD_Handle_t *sd, uint8_t *buf, uint16_t len)
{
    uint16_t crc_recv, crc_calc;

    /* Wait for start block token (0xFE) */
    if (!prv_WaitDataToken(sd, SD_TOKEN_START_BLOCK, SD_DATA_TOKEN_TIMEOUT_MS)) {
        return false;
    }

    /* Read data + 2 bytes CRC */
    uint16_t total_len = len + 2;
    uint8_t *rx_buf = buf; /* Direct DMA into user buffer */

    if (!prv_SpiXferBlocking(sd, NULL, rx_buf, total_len, SD_OP_TIMEOUT_MS)) {
        return false;
    }

    /* Verify CRC16 */
    crc_recv = (uint16_t)buf[len] << 8 | buf[len + 1];
    crc_calc = prv_Crc16(buf, len);

    return (crc_recv == crc_calc);
}

/* Write data block */
static bool prv_WriteBlock(SD_Handle_t *sd, const uint8_t *buf, uint16_t len, uint8_t token)
{
    uint8_t response;
    uint8_t dummy = 0xFF;
    uint16_t crc = prv_Crc16(buf, len);
    uint8_t crc_bytes[2] = { (uint8_t)(crc >> 8), (uint8_t)(crc & 0xFF) };

    /* Send start token */
    if (!prv_SpiXferBlocking(sd, &token, &dummy, 1, 10)) {
        return false;
    }

    /* Send data */
    if (!prv_SpiXferBlocking(sd, buf, NULL, len, SD_OP_TIMEOUT_MS)) {
        return false;
    }

    /* Send CRC16 */
    if (!prv_SpiXferBlocking(sd, crc_bytes, NULL, 2, 10)) {
        return false;
    }

    /* Read data response */
    if (!prv_SpiXferBlocking(sd, &dummy, &response, 1, 10)) {
        return false;
    }

    /* Check if data accepted (0x05) */
    if ((response & 0x1F) != SD_TOKEN_DATA_ACCEPTED) {
        return false;
    }

    /* Wait for write to complete (busy signal) */
    uint32_t start = HAL_GetTick();
    do {
        if (!prv_SpiXferBlocking(sd, &dummy, &response, 1, 10)) {
            return false;
        }
        if (response == 0xFF) { /* Not busy */
            break;
        }
        if (HAL_GetTick() - start >= SD_OP_TIMEOUT_MS) {
            return false;
        }
    } while (1);

    return true;
}

/* Parse CSD register for capacity */
static bool prv_ParseCSD(const uint8_t *csd, SD_Info_t *info)
{
    uint8_t csd_struct = (csd[0] >> 6) & 0x03;

    if (csd_struct == 0) {
        /* CSD Version 1.0 (SDSC) */
        uint16_t c_size = ((csd[6] & 0x03) << 10) | (csd[7] << 2) | ((csd[8] & 0xC0) >> 6);
        uint8_t c_size_mult = ((csd[9] & 0x03) << 1) | ((csd[10] & 0x80) >> 7);
        uint8_t read_bl_len = csd[5] & 0x0F;

        uint32_t block_len = 1 << read_bl_len;
        uint32_t mult = 1 << (c_size_mult + 2);
        uint32_t blocknr = (c_size + 1) * mult;
        uint64_t capacity = (uint64_t)blocknr * block_len;

        info->total_sectors = capacity / SD_SECTOR_SIZE;
        info->capacity_bytes = capacity;
        info->type = SD_TYPE_SDSC;
    } else if (csd_struct == 1) {
        /* CSD Version 2.0 (SDHC/SDXC) */
        uint32_t c_size = ((csd[7] & 0x3F) << 16) | (csd[8] << 8) | csd[9];
        uint64_t capacity = (uint64_t)(c_size + 1) * 512 * 1024; /* in bytes */

        info->total_sectors = (c_size + 1) * 1024; /* 512-byte sectors */
        info->capacity_bytes = capacity;
        info->type = (capacity > 0x80000000ULL) ? SD_TYPE_SDXC : SD_TYPE_SDHC;
    } else {
        return false;
    }

    return true;
}

/* Public API */

bool SD_Init(SD_Handle_t *sd, SpiRaw_Handle_t *spi,
             GPIO_TypeDef *cd_port, uint16_t cd_pin, bool cd_active_low)
{
    if (!sd || !spi) {
        return false;
    }

    memset(sd, 0, sizeof(SD_Handle_t));
    sd->spi = spi;
    sd->cd_port = cd_port;
    sd->cd_pin = cd_pin;
    sd->cd_active_low = cd_active_low;
    sd->initialized = false;
    sd->card_type = SD_TYPE_UNKNOWN;
    sd->total_sectors = 0;

    /* Set CS mode to manual */
    SpiRaw_SetCsMode(spi, SPI_RAW_CS_MANUAL);
    SpiRaw_CsWrite(spi, true); /* CS high initially */

    /* Set slow clock for init (prescaler 128 = 328 kHz @ 42 MHz APB1) */
    if (!SpiRaw_SetPrescaler(spi, SPI_BAUDRATEPRESCALER_128)) {
        return false;
    }

    /* Send 80+ clocks with CS high and MOSI high */
    uint8_t dummy_clocks[10] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    uint8_t dummy_rx[10];
    prv_SpiXferBlocking(sd, dummy_clocks, dummy_rx, 10, 10);

    /* CMD0: GO_IDLE_STATE */
    uint8_t resp[5];
    if (!prv_SendCmd(sd, SD_CMD0, 0, resp, 1, SD_INIT_TIMEOUT_MS)) {
        return false;
    }
    if (resp[0] != SD_R1_IDLE_STATE) {
        return false; /* Card didn't enter idle state */
    }

    /* CMD8: SEND_IF_COND (voltage check 2.7-3.6V, pattern 0xAA) */
    if (!prv_SendCmd(sd, SD_CMD8, 0x1AA, resp, 5, SD_INIT_TIMEOUT_MS)) {
        return false;
    }
    if ((resp[0] & SD_R1_ILLEGAL_COMMAND) || resp[3] != 0x01 || resp[4] != 0xAA) {
        /* Not SDHC/SDXC compatible, but continue for SDSC */
    }

    /* CMD55 + ACMD41 loop: Initialize card */
    uint32_t retries = SD_MAX_INIT_RETRIES;
    bool card_ready = false;

    while (retries--) {
        /* CMD55: APP_CMD */
        if (!prv_SendCmd(sd, SD_CMD55, 0, resp, 1, SD_INIT_TIMEOUT_MS)) {
            return false;
        }

        /* ACMD41: SD_SEND_OP_COND with HCS=1 (host supports high capacity) */
        if (!prv_SendCmd(sd, SD_ACMD41, 0x40000000, resp, 1, SD_INIT_TIMEOUT_MS)) {
            return false;
        }

        if ((resp[0] & SD_R1_IDLE_STATE) == 0) {
            card_ready = true;
            break;
        }

        /* Small delay between retries */
        uint32_t delay_start = HAL_GetTick();
        while (HAL_GetTick() - delay_start < 1) {
            /* busy wait 1ms */
        }
    }

    if (!card_ready) {
        return false; /* Init timeout */
    }

    /* CMD58: READ_OCR to check CCS bit (Card Capacity Status) */
    if (!prv_SendCmd(sd, SD_CMD58, 0, resp, 5, SD_INIT_TIMEOUT_MS)) {
        return false;
    }

    bool is_sdhc = (resp[1] & 0x40) != 0; /* CCS bit in OCR */

    /* CMD16: SET_BLOCKLEN = 512 (only for SDSC) */
    if (!is_sdhc) {
        if (!prv_SendCmd(sd, SD_CMD16, SD_SECTOR_SIZE, resp, 1, SD_INIT_TIMEOUT_MS)) {
            return false;
        }
        if (resp[0] != 0x00) {
            return false;
        }
    }

    /* Switch to fast clock (prescaler 4 = 10.5 MHz @ 42 MHz APB1) */
    if (!SpiRaw_SetPrescaler(spi, SPI_BAUDRATEPRESCALER_4)) {
        return false;
    }

    /* Read CSD for capacity (CMD9) */
    if (!prv_SendCmd(sd, SD_CMD9, 0, resp, 1, SD_INIT_TIMEOUT_MS)) {
        return false;
    }
    if (resp[0] != 0x00) {
        return false;
    }

    /* Read CSD register (16 bytes + CRC) */
    uint8_t csd[18];
    if (!prv_ReadBlock(sd, csd, 16)) {
        return false;
    }

    SD_Info_t info;
    if (!prv_ParseCSD(csd, &info)) {
        return false;
    }

    sd->card_type = info.type;
    sd->total_sectors = info.total_sectors;
    sd->initialized = true;

    return true;
}

void SD_DeInit(SD_Handle_t *sd)
{
    if (!sd) {
        return;
    }
    if (sd->spi) {
        SpiRaw_CsWrite(sd->spi, true);
        SpiRaw_DeInit(sd->spi);
    }
    sd->initialized = false;
}

bool SD_IsPresent(const SD_Handle_t *sd)
{
    (void)sd;
    /* No CD pin on hardware - always return true.
     * Real detection would be: return sd->cd_port ? 
     *   (HAL_GPIO_ReadPin(sd->cd_port, sd->cd_pin) == (sd->cd_active_low ? 0 : 1)) : true;
     */
    return true;
}

bool SD_ReadSector(SD_Handle_t *sd, uint32_t lba, uint8_t *buf)
{
    return SD_ReadSectors(sd, lba, buf, 1);
}

bool SD_WriteSector(SD_Handle_t *sd, uint32_t lba, const uint8_t *buf)
{
    return SD_WriteSectors(sd, lba, buf, 1);
}

bool SD_ReadSectors(SD_Handle_t *sd, uint32_t lba, uint8_t *buf, uint32_t count)
{
    if (!sd || !sd->initialized || !buf || count == 0) {
        return false;
    }

    uint8_t resp;
    uint8_t cmd = (count > 1) ? SD_CMD18 : SD_CMD17;
    uint32_t addr = (sd->card_type == SD_TYPE_SDSC) ? (lba * SD_SECTOR_SIZE) : lba;

    /* Send read command */
    if (!prv_SendCmd(sd, cmd, addr, &resp, 1, SD_OP_TIMEOUT_MS)) {
        return false;
    }
    if (resp != 0x00) {
        return false;
    }

    for (uint32_t i = 0; i < count; i++) {
        if (!prv_ReadBlock(sd, &buf[i * SD_SECTOR_SIZE], SD_SECTOR_SIZE)) {
            /* Try to stop transmission on error */
            if (count > 1) {
                uint8_t stop_cmd = 0xFD; /* Stop transmission token */
                uint8_t dummy = 0xFF;
                SpiRaw_CsWrite(sd->spi, false);
                prv_SpiXferBlocking(sd, &stop_cmd, &dummy, 1, 10);
                SpiRaw_CsWrite(sd->spi, true);
            }
            return false;
        }
    }

    /* For multi-block read, send stop transmission */
    if (count > 1) {
        uint8_t stop_token = SD_TOKEN_STOP_TRAN;
        uint8_t dummy = 0xFF;
        SpiRaw_CsWrite(sd->spi, false);
        prv_SpiXferBlocking(sd, &stop_token, &dummy, 1, 10);
        /* Read one more byte after stop token */
        prv_SpiXferBlocking(sd, &dummy, &dummy, 1, 10);
        SpiRaw_CsWrite(sd->spi, true);
    }

    return true;
}

bool SD_WriteSectors(SD_Handle_t *sd, uint32_t lba, const uint8_t *buf, uint32_t count)
{
    if (!sd || !sd->initialized || !buf || count == 0) {
        return false;
    }

    uint8_t resp;
    uint8_t cmd = (count > 1) ? SD_CMD25 : SD_CMD24;
    uint32_t addr = (sd->card_type == SD_TYPE_SDSC) ? (lba * SD_SECTOR_SIZE) : lba;

    /* Send write command */
    if (!prv_SendCmd(sd, cmd, addr, &resp, 1, SD_OP_TIMEOUT_MS)) {
        return false;
    }
    if (resp != 0x00) {
        return false;
    }

    uint8_t token = (count > 1) ? SD_TOKEN_START_MULTI_WRITE : SD_TOKEN_START_BLOCK;

    for (uint32_t i = 0; i < count; i++) {
        if (!prv_WriteBlock(sd, &buf[i * SD_SECTOR_SIZE], SD_SECTOR_SIZE, token)) {
            return false;
        }
        /* For multi-block, token changes after first block */
        token = SD_TOKEN_START_MULTI_WRITE;
    }

    /* For multi-block write, send stop transmission token */
    if (count > 1) {
        uint8_t stop_token = SD_TOKEN_STOP_TRAN;
        uint8_t dummy = 0xFF;
        SpiRaw_CsWrite(sd->spi, false);
        prv_SpiXferBlocking(sd, &stop_token, &dummy, 1, 10);
        /* Wait for busy to clear */
        uint8_t busy;
        uint32_t start = HAL_GetTick();
        do {
            prv_SpiXferBlocking(sd, &dummy, &busy, 1, 10);
            if (busy == 0xFF) break;
            if (HAL_GetTick() - start >= SD_OP_TIMEOUT_MS) {
                SpiRaw_CsWrite(sd->spi, true);
                return false;
            }
        } while (1);
        SpiRaw_CsWrite(sd->spi, true);
    }

    return true;
}

bool SD_GetInfo(const SD_Handle_t *sd, SD_Info_t *info)
{
    if (!sd || !info || !sd->initialized) {
        return false;
    }

    info->total_sectors = sd->total_sectors;
    info->capacity_bytes = (uint64_t)sd->total_sectors * SD_SECTOR_SIZE;
    info->type = sd->card_type;

    return true;
}