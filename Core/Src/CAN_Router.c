#include "CAN_Router.h"
#include <string.h>

/*
 * CAN Router table and call context contract
 *
 * - The CAN_Device_t table and every ids[] array it points to must have static
 *   lifetime. CAN_Router_Init() stores the pointer and never copies it, so the
 *   caller must keep both reachable for as long as the router is in use.
 * - IDs must be in 0x000..0x7FF. Larger values can never match on RX (the
 *   driver masks the ID) and are rejected on TX by CAN_Router_Send() and
 *   CAN_Router_SendRTR().
 * - Router state and stats are main-loop only. CAN_Router_Process(), the
 *   callbacks it invokes and all getters are not ISR-safe; do not call them
 *   from interrupt context.
 * - With timeout_ms == 0, or with an invalid hb_index (CAN_ROUTER_HB_NONE or
 *   out of range), liveness is not monitored: alive never becomes true, so
 *   CAN_Router_IsAlive() always returns false and on_lost never fires.
 *   CAN_Router_GetLastSeen() returns the tick of the last heartbeat frame
 *   (0 = never seen).
 * - RTR frames are dispatched like data frames and can refresh liveness, so
 *   handlers must inspect frame->rtr when that distinction matters.
 */

typedef struct
{
    uint32_t last_tick;
    bool     alive;
    bool     seen;
} can_dev_state_t;

static const CAN_Device_t *s_devices;
static uint8_t             s_count;
static can_dev_state_t     s_state[CAN_ROUTER_MAX_DEVICES];
static CAN_Router_Stats_t  s_stats;

/* Heartbeat, ancak gecerli bir id listesi ve hb_index varsa etkindir. */
static bool prv_hb_enabled(const CAN_Device_t *dev)
{
    return (dev->ids != NULL) && (dev->id_count != 0U) &&
           (dev->hb_index != CAN_ROUTER_HB_NONE) && (dev->hb_index < dev->id_count);
}

void CAN_Router_Init(const CAN_Device_t *devices, uint8_t count)
{
    memset(s_state, 0, sizeof(s_state));
    memset(&s_stats, 0, sizeof(s_stats));

    s_devices = devices;
    s_count = 0U;

    if (devices == NULL)
    {
        return;
    }

    if (count > CAN_ROUTER_MAX_DEVICES)
    {
        count = (uint8_t)CAN_ROUTER_MAX_DEVICES;
    }

    s_count = count;
}

static void prv_dispatch(const can_frame_t *frame, uint32_t now)
{
    bool any = false;

    for (uint8_t i = 0U; i < s_count; i++)
    {
        const CAN_Device_t *dev = &s_devices[i];
        can_dev_state_t *st = &s_state[i];
        bool matched = false;

        if (dev->ids == NULL)
        {
            continue;
        }

        for (uint8_t j = 0U; j < dev->id_count; j++)
        {
            if (frame->std_id == dev->ids[j])
            {
                matched = true;
                any = true;
                break;
            }
        }

        if (!matched)
        {
            continue;
        }

        /* Heartbeat is keyed on the matched value, not on the match index, so a
         * duplicate heartbeat ID in ids[] still refreshes liveness. */
        bool hb_hit = prv_hb_enabled(dev) && (frame->std_id == dev->ids[dev->hb_index]);

        bool was_alive = st->alive;
        bool was_seen = st->seen;

        if (dev->on_rx != NULL)
        {
            dev->on_rx(i, frame);
        }

        if (hb_hit)
        {
            st->last_tick = now;
            st->seen = true;
            st->alive = true;

            if (!was_alive && was_seen && (dev->on_recovered != NULL))
            {
                dev->on_recovered(i);
            }
        }
    }

    if (any)
    {
        s_stats.rx_dispatched++;
    }
    else
    {
        s_stats.rx_unmatched++;
    }
}

static void prv_check_heartbeats(uint32_t now)
{
    for (uint8_t i = 0U; i < s_count; i++)
    {
        const CAN_Device_t *dev = &s_devices[i];
        can_dev_state_t *st = &s_state[i];

        if ((dev->timeout_ms == 0U) || !prv_hb_enabled(dev) || !st->alive)
        {
            continue;
        }

        if ((now - st->last_tick) >= dev->timeout_ms)
        {
            st->alive = false;
            s_stats.hb_losses++;

            if (dev->on_lost != NULL)
            {
                dev->on_lost(i);
            }
        }
    }
}

void CAN_Router_Process(void)
{
    uint32_t now = HAL_GetTick();
    can_frame_t frame;

    while (can_receive_frame(&frame))
    {
        prv_dispatch(&frame, now);
    }

    prv_check_heartbeats(now);
}

bool CAN_Router_Send(uint16_t id, const uint8_t *data, uint8_t dlc)
{
    if (id > 0x7FFU)
    {
        return false;
    }

    return can_send_frame(id, data, dlc);
}

bool CAN_Router_SendRTR(uint16_t id, uint8_t dlc)
{
    if (id > 0x7FFU)
    {
        return false;
    }

    return can_send_rtr(id, dlc);
}

bool CAN_Router_IsAlive(uint8_t dev_idx)
{
    if (dev_idx >= s_count)
    {
        return false;
    }

    return s_state[dev_idx].alive;
}

uint32_t CAN_Router_GetLastSeen(uint8_t dev_idx)
{
    if (dev_idx >= s_count)
    {
        return 0U;
    }

    return s_state[dev_idx].last_tick;
}

uint8_t CAN_Router_GetDeviceCount(void)
{
    return s_count;
}

void CAN_Router_GetStats(CAN_Router_Stats_t *out)
{
    if (out != NULL)
    {
        *out = s_stats;
    }
}
