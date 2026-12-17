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

  /* g_boot_seconds: 2026-01-01 00:00:00'dan bu yana geçen saniye */
  uint32_t days = t / 86400U;
  t %= 86400U;
  hour = (uint8_t)(t / 3600U);
  t %= 3600U;
  min = (uint8_t)(t / 60U);
  sec = (uint8_t)(t % 60U);

  while (1)
  {
    bool leap = ((year % 4U) == 0U && (year % 100U) != 0U) || ((year % 400U) == 0U);
    uint32_t days_in_year = leap ? 366U : 365U;
    if (days < days_in_year)
    {
      break;
    }
    days -= days_in_year;
    year++;
  }

  static const uint8_t month_days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  while (1)
  {
    uint8_t dim = month_days[month - 1U];
    if (month == 2U)
    {
      bool leap = ((year % 4U) == 0U && (year % 100U) != 0U) || ((year % 400U) == 0U);
      if (leap)
      {
        dim = 29U;
      }
    }
    if (days < dim)
    {
      break;
    }
    days -= dim;
    month++;
  }
  day = (uint8_t)(days + 1U);

  return ((uint32_t)(year - 1980U) << 25) | ((uint32_t)month << 21) | ((uint32_t)day << 16) |
         ((uint32_t)hour << 11) | ((uint32_t)min << 5) | (uint32_t)(sec >> 1);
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
