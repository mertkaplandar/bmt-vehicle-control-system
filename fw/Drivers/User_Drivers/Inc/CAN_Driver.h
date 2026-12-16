#ifndef CAN_DRIVER_H
#define CAN_DRIVER_H

#include "stm32f4xx_hal.h"
#include <stdint.h>
#include <stdbool.h>

#ifndef CAN_RX_RING_SIZE
#define CAN_RX_RING_SIZE 64U
#endif

#ifndef CAN_TX_RING_SIZE
#define CAN_TX_RING_SIZE 32U
#endif

typedef struct {
    uint16_t std_id;     /* 11-bit standart ID (0x000 - 0x7FF) */
    uint8_t  dlc;        /* Veri uzunlugu (0 - 8 byte) */
    uint8_t  rtr;        /* CAN_RTR_DATA veya CAN_RTR_REMOTE */
    uint8_t  data[8];    /* Ham payload byte'lari */
    uint32_t timestamp;  /* HAL_GetTick() anlik damgasi */
} can_frame_t;

typedef struct {
    volatile uint32_t rx_count;
    volatile uint32_t tx_count;
    volatile uint32_t rx_overrun;
    volatile uint32_t tx_drop;
    volatile uint32_t error_count;
    volatile uint32_t bus_off_recoveries;
    volatile uint32_t last_error_code;
    volatile uint8_t  tec;
    volatile uint8_t  rec;
} can_stats_t;

bool can_driver_init(CAN_HandleTypeDef *hcan);
bool can_config_filter_std(uint8_t bank, uint16_t std_id, uint16_t mask, uint32_t fifo);
bool can_send_frame(uint16_t std_id, const uint8_t *data, uint8_t dlc);
bool can_send_rtr(uint16_t std_id, uint8_t dlc);
bool can_receive_frame(can_frame_t *frame);
void can_process_tx(void);
uint16_t can_rx_available(void);
uint16_t can_tx_pending(void);
bool can_is_bus_off(void);
void can_get_stats(can_stats_t *out_stats);

/* HAL callback baglantilari */
void can_driver_rx_fifo0_callback(CAN_HandleTypeDef *hcan);
void can_driver_rx_fifo1_callback(CAN_HandleTypeDef *hcan);
void can_driver_tx_complete_callback(CAN_HandleTypeDef *hcan);
void can_driver_error_callback(CAN_HandleTypeDef *hcan);

#endif /* CAN_DRIVER_H */
