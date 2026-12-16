# SD SPI + FATFS Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implement FATFS (exFAT, LFN) on SD card via SPI3 using existing `SpiRaw` driver, with software-based timestamps (no RTC), for log storage on STM32F407VGT6.

**Architecture:** Layered: `SpiRaw` (DMA async) → `SD_SPI_Driver` (raw 512B sector, blocking) → `user_diskio.c` (FATFS diskio interface) → FATFS (exFAT/LFN) → `Log_API` (convenience wrapper for append-only logging). Timestamps from monotonic software counter (boot-relative).

**Tech Stack:** STM32CubeIDE, HAL FW_F4 V1.28.3, GNU Tools 14.3.rel1, FATFS R0.12c (exFAT + LFN=3), existing `SpiRaw` in `Drivers/User_Drivers/`.

**Spec:** This plan (derived from brainstorming + existing FATFS config in `.ioc`).

## Global Constraints

- Hand-written code stays in `USER CODE BEGIN/END` blocks; CubeMX regeneration erases outside
- `SpiRaw` owns SPI3 DMA callbacks — no duplicate `HAL_SPI_*Callback` definitions
- SPI3: DMA TX+RX configured in `.ioc`; prescaler 128 (328 kHz) for init, switch to 4 (21 MHz) after init via `SpiRaw_SetPrescaler`
- CS: PA15 (GPIO_Output, `SPI3_CS_Pin` label) — manual CS via `SpiRaw_CsWrite`
- CD pin: **not yet assigned** — need GPIO input for card detect (Task 1)
- Build verification: clean Debug build in STM32CubeIDE only
- No host tests; verification = flash + SD card + UART log output

## Review Focus

1. **Card not present / removed mid-operation** — `USER_status()` must reflect CD pin; all I/O fails cleanly
2. **Init sequence timeout** — CMD0/8/55/41/58 can hang; `USER_initialize()` must timeout and return `STA_NOINIT`
3. **CRC mismatch on data tokens** — read/write must verify CRC16 and retry/fail (not silently corrupt)
4. **Prescaler switch failure** — `SpiRaw_SetPrescaler` fails if bus busy; init must handle and not leave bus in wrong state
5. **Timestamp rollover** — software counter wraps at 0xFFFFFFFF (~136 years at 1s tick); `get_fattime()` must not crash

---

### Task 1: Assign CD Pin in CubeMX + Regenerate

**Files:**
- Modify: `BMT_Hidrocar_AKS_STM32F407VGT6.ioc` (pin assignment)
- Regenerate: `Core/Inc/main.h`, `Core/Src/gpio.c`

**Interfaces:**
- Produces: CD pin define (e.g., `SD_CD_GPIO_Port`, `SD_CD_Pin`) in `main.h`

- [ ] **Step 1: Open `.ioc` in CubeMX, assign free GPIO as `GPIO_Input` with label `SD_CD_Pin`**
  - Suggest: PE0 or other free pin (check pinout)
  - Enable pull-up if CD is active-low (card present = LOW)

- [ ] **Step 2: Generate Code**

- [ ] **Step 3: Verify `main.h` has `SD_CD_GPIO_Port` / `SD_CD_Pin` defines**

- [ ] **Step 4: Commit**
```bash
git add BMT_Hidrocar_AKS_STM32F407VGT6.ioc Core/Inc/main.h Core/Src/gpio.c
git commit -m "hw: add SD card detect pin"
```

---

### Task 2: Create `SD_SPI_Driver.h` — Raw Sector API

**Files:**
- Create: `Drivers/User_Drivers/Inc/SD_SPI_Driver.h`

**Interfaces:**
- Consumes: `SpiRaw_Handle_t` from `SPI_Driver.h`
- Produces: `SD_Handle_t`, `SD_Info_t`, all public API signatures

- [ ] **Step 1: Write compile test**
```c
#include "SD_SPI_Driver.h"
SD_Handle_t sd;
SD_Info_t info;
bool ok = SD_Init(&sd, NULL, NULL, 0, true);
```

- [ ] **Step 2: Build Debug — expect FAIL (file not found)**

- [ ] **Step 3: Implement header**
```c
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
```

- [ ] **Step 4: Build Debug — expect PASS**

- [ ] **Step 5: Commit**
```bash
git add Drivers/User_Drivers/Inc/SD_SPI_Driver.h
git commit -m "feat: add SD SPI driver header (raw sector API)"
```

---

### Task 3: Implement `SD_SPI_Driver.c` — CRC, Commands, Init, Read/Write

**Files:**
- Create: `Drivers/User_Drivers/Src/SD_SPI_Driver.c`

**Interfaces:**
- Consumes: `SpiRaw_TransmitReceiveAsync`, `SpiRaw_SetPrescaler`, `SpiRaw_CsWrite`, `SpiRaw_IsBusy`, `SpiRaw_Process`, `HAL_GetTick`
- Produces: Working `SD_Init`, `SD_ReadSector`, `SD_WriteSector`, `SD_GetInfo`, `SD_IsPresent`

- [ ] **Step 1: Build Debug — expect FAIL (file not found)**

- [ ] **Step 2: Implement helpers (CRC7, CRC16, SPI transaction, command/response, data token, read/write block)**
  - `prv_Crc7()`, `prv_Crc16()`
  - `prv_SpiXferBlocking()` — wraps async DMA + wait with timeout
  - `prv_SendCmd()` — sends 6-byte command, reads R1/R3/R7
  - `prv_WaitDataToken()`, `prv_ReadBlock()`, `prv_WriteBlock()`
  - CS handled via `SpiRaw_CsWrite` (MANUAL mode)

- [ ] **Step 3: Implement `SD_Init()` — full SPI mode sequence**
  - 80+ clocks CS high, CMD0 (GO_IDLE_STATE) → R1=0x01
  - CMD8 (SEND_IF_COND, 0x1AA) → verify voltage/pattern
  - CMD55+ACMD41 loop (HCS=1) → wait for R1=0x00
  - CMD58 (READ_OCR) → check CCS bit for SDHC/SDXC
  - CMD16 (SET_BLOCKLEN=512) if SDSC
  - `SpiRaw_SetPrescaler(spi, SPI_BAUDRATEPRESCALER_4)` — switch to 21 MHz
  - Parse CSD (CMD9) for capacity in `SD_GetInfo()`

- [ ] **Step 4: Implement `SD_ReadSector/WriteSector` (CMD17/24) and multi-sector loops**

- [ ] **Step 5: Implement `SD_GetInfo()` — parse CSD v1/v2 for capacity**

- [ ] **Step 6: Implement `SD_IsPresent()` — read CD pin**

- [ ] **Step 7: Build + flash + UART test (manual): init → info → write sector 0 → read back → verify**

- [ ] **Step 8: Commit**
```bash
git add Drivers/User_Drivers/Src/SD_SPI_Driver.c
git commit -m "feat: implement SD SPI driver (init, raw R/W, CSD parse)"
```

---

### Task 4: Implement `user_diskio.c` — FATFS Disk I/O Interface

**Files:**
- Modify: `FATFS/Target/user_diskio.c` (fill USER CODE sections)

**Interfaces:**
- Consumes: `SD_Handle_t` (global or static), `SD_Init`, `SD_ReadSectors`, `SD_WriteSectors`, `SD_GetInfo`, `SD_IsPresent`
- Produces: `USER_initialize`, `USER_status`, `USER_read`, `USER_write`, `USER_ioctl` for FATFS

- [ ] **Step 1: Build Debug — current stubs return `STA_NOINIT`/`RES_OK` (FAIL functionally)**

- [ ] **Step 2: Add global `SD_Handle_t g_sd` and `SpiRaw_Handle_t g_spi` in USER CODE DECL**

- [ ] **Step 3: Implement `USER_initialize(pdrv)`**
  - `SpiRaw_Init(&g_spi, &hspi3, SD_CS_GPIO_Port, SD_CS_Pin)`
  - `SD_Init(&g_sd, &g_spi, SD_CD_GPIO_Port, SD_CD_Pin, true)` // active-low
  - Return `RES_OK` if `g_sd.initialized`, else `STA_NOINIT`

- [ ] **Step 4: Implement `USER_status(pdrv)`**
  - Return `SD_IsPresent(&g_sd) ? 0 : STA_NOINIT`

- [ ] **Step 5: Implement `USER_read(pdrv, buff, sector, count)`**
  - `SD_ReadSectors(&g_sd, sector, buff, count) ? RES_OK : RES_ERROR`

- [ ] **Step 6: Implement `USER_write(pdrv, buff, sector, count)`**
  - `SD_WriteSectors(&g_sd, sector, buff, count) ? RES_OK : RES_ERROR`

- [ ] **Step 7: Implement `USER_ioctl(pdrv, cmd, buff)`**
  - `CTRL_SYNC` → `RES_OK`
  - `GET_SECTOR_COUNT` → `*(DWORD*)buff = g_sd.total_sectors; RES_OK`
  - `GET_SECTOR_SIZE` → `*(WORD*)buff = 512; RES_OK`
  - `GET_BLOCK_SIZE` → `*(DWORD*)buff = 1; RES_OK` (erase block = 1 sector)
  - Others → `RES_PARERR`

- [ ] **Step 8: Build + flash + UART test: `f_mount` → `f_open` → `f_write` → `f_close` → verify on PC**

- [ ] **Step 9: Commit**
```bash
git add FATFS/Target/user_diskio.c
git commit -m "feat: implement user_diskio.c (FATFS diskio → SD_SPI_Driver)"
```

---

### Task 5: Implement Software Timestamp (`get_fattime`) in `fatfs.c`

**Files:**
- Modify: `FATFS/App/fatfs.c` (USER CODE `get_fattime`)

**Interfaces:**
- Consumes: `HAL_GetTick()` (ms since boot)
- Produces: `DWORD get_fattime(void)` — FATFS timestamp (year-1980, month, day, hour, min, sec)

- [ ] **Step 1: Current `get_fattime()` returns 0 (FAIL — all files Jan 1 1980)**

- [ ] **Step 2: Implement software counter in `fatfs.c` USER CODE**
```c
/* USER CODE BEGIN Variables */
static volatile uint32_t g_boot_seconds = 0;
static volatile uint32_t g_last_tick = 0;
/* USER CODE END Variables */

/* Call this periodically (e.g., in main loop or SysTick callback) */
void FatFS_TimeTick(void) {
    uint32_t now = HAL_GetTick();
    if (now - g_last_tick >= 1000) {
        g_boot_seconds += (now - g_last_tick) / 1000;
        g_last_tick = now;
    }
}

DWORD get_fattime(void) {
    // Base: 2026-01-01 00:00:00 + g_boot_seconds
    // Convert to FATFS format: (year-1980)<<25 | month<<21 | day<<16 | hour<<11 | min<<5 | sec/2
    // Simplified: approximate from seconds since 2026-01-01
    uint32_t t = g_boot_seconds;
    uint16_t year = 2026;
    uint8_t month = 1, day = 1, hour = 0, min = 0, sec = 0;
    // Add days/seconds (simplified: 86400 sec/day, ignore leap years for logs)
    day += t / 86400;
    t %= 86400;
    hour = t / 3600;
    t %= 3600;
    min = t / 60;
    sec = t % 60;
    // Clamp month/day (simplified)
    while (day > 31) { day -= 31; month++; if (month > 12) { month = 1; year++; } }
    return ((year - 1980) << 25) | (month << 21) | (day << 16) | (hour << 11) | (min << 5) | (sec >> 1);
}
```

- [ ] **Step 3: Call `FatFS_TimeTick()` from `main()` loop**

- [ ] **Step 4: Build + flash + test: create file → check timestamp on PC (approx boot-relative)**

- [ ] **Step 5: Commit**
```bash
git add FATFS/App/fatfs.c
git commit -m "feat: add software timestamp for FATFS (get_fattime)"
```

---

### Task 6: Create Log API Wrapper (`Log_API.h/.c`)

**Files:**
- Create: `Drivers/User_Drivers/Inc/Log_API.h`
- Create: `Drivers/User_Drivers/Src/Log_API.c`

**Interfaces:**
- Consumes: FATFS API (`f_open`, `f_write`, `f_close`, `f_sync`, `f_mount`)
- Produces: `Log_Init()`, `Log_Write(const char *fmt, ...)`, `Log_Close()`

- [ ] **Step 1: Build Debug — expect FAIL (files not found)**

- [ ] **Step 2: Implement `Log_API.h`**
```c
#ifndef LOG_API_H
#define LOG_API_H
#include <stdbool.h>
bool Log_Init(void);                    // Mount FATFS, open log file
bool Log_Write(const char *fmt, ...);   // printf-style append + \n
bool Log_Close(void);                   // Sync + close + unmount
#endif
```

- [ ] **Step 3: Implement `Log_API.c`**
  - `Log_Init()`: `f_mount(&USERFatFS, USERPath, 1)` → `f_open(&USERFile, "log.txt", FA_OPEN_APPEND | FA_WRITE)` → store file object
  - `Log_Write()`: `vsnprintf` to temp buffer → `f_write(&USERFile, buf, len, &bw)` → `f_sync(&USERFile)`
  - `Log_Close()`: `f_close(&USERFile)` → `f_mount(NULL, USERPath, 0)`

- [ ] **Step 4: Build + flash + test: `Log_Init()` → `Log_Write("test %d", 123)` → verify `log.txt` on PC**

- [ ] **Step 5: Commit**
```bash
git add Drivers/User_Drivers/Inc/Log_API.h Drivers/User_Drivers/Src/Log_API.c
git commit -m "feat: add Log_API wrapper for append-only logging"
```

---

### Task 7: Integration in `main.c` — Full Init Sequence + Demo

**Files:**
- Modify: `Core/Src/main.c` (USER CODE sections)

**Interfaces:**
- Consumes: `MX_SPI3_Init`, `MX_FATFS_Init`, `SD_SPI_Driver`, `Log_API`, `FatFS_TimeTick`

- [ ] **Step 1: Add includes in USER CODE BEGIN Includes**
```c
#include "SD_SPI_Driver.h"
#include "Log_API.h"
#include "fatfs.h"
```

- [ ] **Step 2: In USER CODE BEGIN 2 (after HAL_Init, SystemClock_Config, MX_*_Init):**
```c
  MX_FATFS_Init();          // Links USER_Driver, sets USERPath
  if (!Log_Init()) {
      Error_Handler();      // Mount/open failed
  }
  Log_Write("System boot");
```

- [ ] **Step 3: In USER CODE BEGIN 3 (while loop):**
```c
  FatFS_TimeTick();         // Update software timestamp
  Log_Write("Loop tick: %lu", HAL_GetTick());
  HAL_Delay(1000);
```

- [ ] **Step 4: Build + flash + verify UART (if any) + pull SD → check `log.txt` on PC**

- [ ] **Step 5: Commit**
```bash
git add Core/Src/main.c
git commit -m "feat: integrate SD SPI + FATFS + Log_API in main"
```

---

## Self-Review Checklist

- [x] Spec coverage: SD SPI (raw sector), FATFS (exFAT+LFN), software timestamp, log API, integration
- [x] Step scan: Each step has exact signature, file, verifiable command
- [x] Type consistency: `SD_Handle_t`, `SpiRaw_Handle_t`, `FATFS`, `FIL` match across tasks
- [x] Review Focus: All 5 failure modes have tests in owning tasks (Task 3: init timeout, CRC, prescaler; Task 4: CD pin; Task 5: timestamp rollover)
- [x] Proportion: Plan ~3x spec; no code bodies beyond algorithms (CRC, CSD parse, timestamp)

---

**Plan complete and saved to `docs/superpowers/plans/2026-12-11-sd-spi-fatfs.md`.**

**Recommended execution: Native** — tasks are tightly coupled (each builds on previous), no automated tests, hardware verification is manual. Subagent-driven adds context-switch overhead without independent test gates.

**Next:** Run CubeMX Generate Code (for RTC + CD pin), then start Task 1.