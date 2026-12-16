/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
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

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "I2C_Driver.h"
/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */
extern SPI_HandleTypeDef hspi3;
extern I2C_HandleTypeDef hi2c1;
extern I2C_HandleTypeDef hi2c2;
extern I2C_HandleTypeDef hi2c3;
extern I2C_DrvHandle_t i2c1_drv;
extern I2C_DrvHandle_t i2c2_drv;
extern I2C_DrvHandle_t i2c3_drv;
#if I2C_DRV_USE_DMA
extern DMA_HandleTypeDef hdma_i2c1_rx;
extern DMA_HandleTypeDef hdma_i2c1_tx;
extern DMA_HandleTypeDef hdma_i2c2_rx;
extern DMA_HandleTypeDef hdma_i2c2_tx;
extern DMA_HandleTypeDef hdma_i2c3_rx;
extern DMA_HandleTypeDef hdma_i2c3_tx;
#endif
/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define USER_LED_2_Pin GPIO_PIN_2
#define USER_LED_2_GPIO_Port GPIOE
#define USER_LED_3_Pin GPIO_PIN_3
#define USER_LED_3_GPIO_Port GPIOE
#define USER_LED_4_Pin GPIO_PIN_4
#define USER_LED_4_GPIO_Port GPIOE
#define USER_BUTTON_1_Pin GPIO_PIN_5
#define USER_BUTTON_1_GPIO_Port GPIOE
#define USER_BUTTON_2_Pin GPIO_PIN_6
#define USER_BUTTON_2_GPIO_Port GPIOE
#define INT_LED_Pin GPIO_PIN_13
#define INT_LED_GPIO_Port GPIOC
#define RELAY_1_Pin GPIO_PIN_11
#define RELAY_1_GPIO_Port GPIOE
#define RELAY_2_Pin GPIO_PIN_12
#define RELAY_2_GPIO_Port GPIOE
#define RELAY_3_Pin GPIO_PIN_13
#define RELAY_3_GPIO_Port GPIOE
#define LORA_AUX_Pin GPIO_PIN_10
#define LORA_AUX_GPIO_Port GPIOD
#define LORA_M0_Pin GPIO_PIN_11
#define LORA_M0_GPIO_Port GPIOD
#define LORA_M1_Pin GPIO_PIN_12
#define LORA_M1_GPIO_Port GPIOD
#define USER_LED_1_Pin GPIO_PIN_1
#define USER_LED_1_GPIO_Port GPIOE

/* USER CODE BEGIN Private defines */
#define SD_CS_Pin GPIO_PIN_15
#define SD_CS_GPIO_Port GPIOA
/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
