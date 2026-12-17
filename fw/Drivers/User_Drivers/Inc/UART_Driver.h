#ifndef UART_RAW_DRV_H
#define UART_RAW_DRV_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

/* Buffer ve Kuyruk Boyutları */
#define UART_RAW_DMA_RX_SIZE     256U
#define UART_RAW_SW_RX_SIZE      512U

#define UART_RAW_TX_QUEUE_LEN    16U
#define UART_RAW_TX_MAX_CHUNK    128U

typedef struct
{
    uint32_t rx_bytes_total;
    uint32_t rx_sw_overflows;
    uint32_t tx_enqueued;
    uint32_t tx_sent_chunks;
    uint32_t tx_dropped;
    uint32_t recoveries;
} UartRaw_Stats_t;

typedef struct
{
    UART_HandleTypeDef *huart;

    /* DMA RX Circular Buffer */
    uint8_t dma_rx_buf[UART_RAW_DMA_RX_SIZE];
    uint16_t dma_last_idx;
    /* DMA yoksa kesme (IT) tabanlı RX için tek bayt tamponu */
    uint8_t rx_it_byte;

    /* Yazılımsal RX Ring Buffer (Ham Bayt Akışı) */
    uint8_t sw_rx_buf[UART_RAW_SW_RX_SIZE];
    volatile uint16_t sw_rx_head;
    volatile uint16_t sw_rx_tail;

    /* Yazılımsal TX Kuyruğu */
    uint8_t tx_queue[UART_RAW_TX_QUEUE_LEN][UART_RAW_TX_MAX_CHUNK];
    uint16_t tx_sizes[UART_RAW_TX_QUEUE_LEN];
    volatile uint8_t tx_head;
    volatile uint8_t tx_tail;
    volatile bool tx_busy;
    uint8_t tx_active_buf[UART_RAW_TX_MAX_CHUNK];

    /* Kilitlenme / Hata Kurtarma Bayrağı */
    volatile bool need_recover;

    UartRaw_Stats_t stats;
} UartRaw_Handle_t;

/* Başlatma, Döngü ve Kurtarma */
bool UartRaw_Init(UartRaw_Handle_t *drv, UART_HandleTypeDef *huart);
void UartRaw_Process(UartRaw_Handle_t *drv);
void UartRaw_Recover(UartRaw_Handle_t *drv);
void UartRaw_FlushRx(UartRaw_Handle_t *drv);

/* Ham Veri Okuma ve Gönderme */
uint16_t UartRaw_Available(const UartRaw_Handle_t *drv);
uint16_t UartRaw_Read(UartRaw_Handle_t *drv, uint8_t *dst, uint16_t max_len);
bool     UartRaw_Send(UartRaw_Handle_t *drv, const uint8_t *data, uint16_t len);

/* Kesme ve HAL Callback Bağlantıları */
void UartRaw_IRQHandler(UartRaw_Handle_t *drv);
void UartRaw_RxCpltCallback(UartRaw_Handle_t *drv, UART_HandleTypeDef *huart);
void UartRaw_TxCpltCallback(UartRaw_Handle_t *drv, UART_HandleTypeDef *huart);
void UartRaw_ErrorCallback(UartRaw_Handle_t *drv, UART_HandleTypeDef *huart);

#endif /* UART_RAW_DRV_H */
