#ifndef INC_CAN_ROUTER_H_
#define INC_CAN_ROUTER_H_

#include "../../Drivers/User_Drivers/Inc/CAN_Driver.h"
#include <stdint.h>
#include <stdbool.h>

#ifndef CAN_ROUTER_MAX_DEVICES
#define CAN_ROUTER_MAX_DEVICES 8U
#endif

#define CAN_ROUTER_HB_NONE 0xFFU

typedef void (*CAN_RxCallback_t)(uint8_t dev_idx, const can_frame_t *frame);
typedef void (*CAN_HbCallback_t)(uint8_t dev_idx);

typedef struct
{
    const char      *name;        /* Opsiyonel, NULL olabilir */
    const uint16_t  *ids;         /* Dinlenecek ID listesi (tam eslesme) */
    uint8_t          id_count;
    uint8_t          hb_index;    /* ids[] icindeki heartbeat girdisi; CAN_ROUTER_HB_NONE = kapali */
    uint32_t         timeout_ms;  /* 0 = kapali */
    CAN_RxCallback_t on_rx;       /* NULL olabilir */
    CAN_HbCallback_t on_lost;
    CAN_HbCallback_t on_recovered;
} CAN_Device_t;

typedef struct
{
    uint32_t rx_dispatched;
    uint32_t rx_unmatched;
    uint32_t hb_losses;
} CAN_Router_Stats_t;

void     CAN_Router_Init(const CAN_Device_t *devices, uint8_t count);
void     CAN_Router_Process(void);
bool     CAN_Router_Send(uint16_t id, const uint8_t *data, uint8_t dlc);
bool     CAN_Router_SendRTR(uint16_t id, uint8_t dlc);
bool     CAN_Router_IsAlive(uint8_t dev_idx);
uint32_t CAN_Router_GetLastSeen(uint8_t dev_idx);
uint8_t  CAN_Router_GetDeviceCount(void);
void     CAN_Router_GetStats(CAN_Router_Stats_t *out);

#endif /* INC_CAN_ROUTER_H_ */
