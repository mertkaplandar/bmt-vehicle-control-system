/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file   fatfs.c
  * @brief  Code for fatfs applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
#include "fatfs.h"

uint8_t retUSER;    /* Return value for USER */
char USERPath[4];   /* USER logical drive path */
FATFS USERFatFS;    /* File system object for USER logical drive */
FIL USERFile;       /* File object for USER */

/* USER CODE BEGIN Variables */
static volatile uint32_t g_boot_seconds = 0;
static volatile uint32_t g_last_tick = 0;
/* USER CODE END Variables */

void MX_FATFS_Init(void)
{
  /*## FatFS: Link the USER driver ###########################*/
  retUSER = FATFS_LinkDriver(&USER_Driver, USERPath);

  /* USER CODE BEGIN Init */
  /* additional user code for init */
  /* USER CODE END Init */
}

/**
  * @brief  Gets Time from RTC
  * @param  None
  * @retval Time in DWORD
  */
DWORD get_fattime(void)
{
  /* USER CODE BEGIN get_fattime */
  uint32_t t = g_boot_seconds;
  uint16_t year = 2026;
  uint8_t month = 1, day = 1, hour = 0, min = 0, sec = 0;

  // Add days/seconds (86400 sec/day, ignore leap years for logs)
  day += t / 86400;
  t %= 86400;
  hour = t / 3600;
  t %= 3600;
  min = t / 60;
  sec = t % 60;

  // Clamp month/day (simplified: 31 days/month)
  while (day > 31) { day -= 31; month++; if (month > 12) { month = 1; year++; } }

  return ((year - 1980) << 25) | (month << 21) | (day << 16) | (hour << 11) | (min << 5) | (sec >> 1);
  /* USER CODE END get_fattime */
}

/* USER CODE BEGIN Application */
void FatFS_TimeTick(void) {
    uint32_t now = HAL_GetTick();
    if (now - g_last_tick >= 1000) {
        g_boot_seconds += (now - g_last_tick) / 1000;
        g_last_tick = now;
    }
}
/* USER CODE END Application */
