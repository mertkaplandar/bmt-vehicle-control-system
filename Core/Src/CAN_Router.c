#include "CAN_Router.h"
#include <string.h>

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
    return (dev->ids != NULL) && (dev->id_count != 0U) && (dev->hb_index < dev->id_count);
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
        uint8_t match_idx = 0U;

        if (dev->ids == NULL)
        {
            continue;
        }

        for (uint8_t j = 0U; j < dev->id_count; j++)
        {
            if (frame->std_id == dev->ids[j])
            {
                matched = true;
                match_idx = j;
                any = true;
                break;
            }
        }

        if (!matched)
        {
            continue;
        }

        bool was_alive = st->alive;
        bool was_seen = st->seen;

        if (dev->on_rx != NULL)
        {
            dev->on_rx(i, frame);
        }

        if (prv_hb_enabled(dev) && (match_idx == dev->hb_index))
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
    return can_send_frame(id, data, dlc);
}

bool CAN_Router_SendRTR(uint16_t id, uint8_t dlc)
{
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
