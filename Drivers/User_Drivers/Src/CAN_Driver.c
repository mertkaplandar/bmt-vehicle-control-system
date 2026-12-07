#include "../../User_Drivers/Inc/CAN_Driver.h"

#include <string.h>

static CAN_HandleTypeDef *s_hcan = NULL;

static can_frame_t s_rx_ring[CAN_RX_RING_SIZE];
static volatile uint16_t s_rx_head = 0U;
static volatile uint16_t s_rx_tail = 0U;

static can_frame_t s_tx_ring[CAN_TX_RING_SIZE];
static volatile uint16_t s_tx_head = 0U;
static volatile uint16_t s_tx_tail = 0U;

static volatile bool s_bus_off_pending = false;
static volatile bool s_init_phase_active = false;
static can_stats_t s_stats = {0};

static inline uint16_t next_idx(uint16_t idx, uint16_t size)
{
    return (uint16_t)((idx + 1U) % size);
}

static uint32_t enter_critical(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static void exit_critical(uint32_t primask)
{
    if (!primask) {
        __enable_irq();
    }
}

static bool rx_push_isr(const can_frame_t *frame)
{
    uint16_t next = next_idx(s_rx_head, CAN_RX_RING_SIZE);
    if (next == s_rx_tail) {
        s_stats.rx_overrun++;
        return false;
    }
    s_rx_ring[s_rx_head] = *frame;
    s_rx_head = next;
    s_stats.rx_count++;
    return true;
}

static bool tx_push_ring(const can_frame_t *frame)
{
    uint32_t pm = enter_critical();
    uint16_t next = next_idx(s_tx_head, CAN_TX_RING_SIZE);
    if (next == s_tx_tail) {
        exit_critical(pm);
        s_stats.tx_drop++;
        return false;
    }
    s_tx_ring[s_tx_head] = *frame;
    s_tx_head = next;
    exit_critical(pm);
    return true;
}

static bool tx_peek_ring(can_frame_t *frame)
{
    uint32_t pm = enter_critical();
    if (s_tx_head == s_tx_tail) {
        exit_critical(pm);
        return false;
    }
    *frame = s_tx_ring[s_tx_tail];
    exit_critical(pm);
    return true;
}

static void tx_consume_ring(void)
{
    uint32_t pm = enter_critical();
    if (s_tx_head != s_tx_tail) {
        s_tx_tail = next_idx(s_tx_tail, CAN_TX_RING_SIZE);
    }
    exit_critical(pm);
}

static bool transmit_hw_frame(const can_frame_t *frame)
{
    if (s_hcan == NULL || s_bus_off_pending) {
        return false;
    }

    if (HAL_CAN_GetTxMailboxesFreeLevel(s_hcan) == 0U) {
        return false;
    }

    CAN_TxHeaderTypeDef tx_header = {0};
    tx_header.StdId = (uint32_t)(frame->std_id & 0x7FFU);
    tx_header.ExtId = 0U;
    tx_header.IDE = CAN_ID_STD;
    tx_header.RTR = frame->rtr;
    tx_header.DLC = frame->dlc;
    tx_header.TransmitGlobalTime = DISABLE;

    uint32_t tx_mailbox = 0U;
    uint8_t payload[8] = {0};
    if (frame->dlc > 0U && frame->rtr == CAN_RTR_DATA) {
        memcpy(payload, frame->data, frame->dlc);
    }

    if (HAL_CAN_AddTxMessage(s_hcan, &tx_header, payload, &tx_mailbox) != HAL_OK) {
        return false;
    }

    uint32_t pm = enter_critical();
    s_stats.tx_count++;
    exit_critical(pm);
    return true;
}

/* Bloklamayan bus-off kurtarma adimi: AutoBusOff donanimi toparladiginda bayragi temizler */
static void service_bus_off_nonblocking(void)
{
    if (s_hcan == NULL || !s_bus_off_pending) {
        return;
    }

    uint32_t esr = s_hcan->Instance->ESR;
    if ((esr & CAN_ESR_BOFF) == 0U) {
        s_bus_off_pending = false;
        s_init_phase_active = false;
        HAL_CAN_ResetError(s_hcan);

        uint32_t pm = enter_critical();
        s_stats.bus_off_recoveries++;
        exit_critical(pm);
        return;
    }

    /* AutoBusOff aktif olsa da donanim INRQ'da kaldiysa cikis sagla */
    if (!s_init_phase_active && (s_hcan->Instance->MSR & CAN_MSR_INAK) != 0U) {
        s_hcan->Instance->MCR &= ~CAN_MCR_INRQ;
        s_init_phase_active = true;
    }
}

static bool configure_875k_timing_and_filter(CAN_HandleTypeDef *hcan)
{
    /* PCLK1 = 42 MHz varsayimi: 42 MHz / (3 * (1 + 13 + 2)) = 875 kbps */
    hcan->Init.Prescaler = 3U;
    hcan->Init.Mode = CAN_MODE_NORMAL;
    hcan->Init.SyncJumpWidth = CAN_SJW_1TQ;
    hcan->Init.TimeSeg1 = CAN_BS1_13TQ;
    hcan->Init.TimeSeg2 = CAN_BS2_2TQ;
    hcan->Init.TimeTriggeredMode = DISABLE;
    hcan->Init.AutoBusOff = ENABLE;
    hcan->Init.AutoWakeUp = DISABLE;
    hcan->Init.AutoRetransmission = ENABLE;
    hcan->Init.ReceiveFifoLocked = DISABLE;
    hcan->Init.TransmitFifoPriority = ENABLE;

    if (HAL_CAN_Init(hcan) != HAL_OK) {
        return false;
    }

    CAN_FilterTypeDef filter = {0};
    filter.FilterBank = 0U;
    filter.FilterMode = CAN_FILTERMODE_IDMASK;
    filter.FilterScale = CAN_FILTERSCALE_32BIT;
    filter.FilterIdHigh = 0x0000U;
    filter.FilterIdLow = 0x0000U;
    filter.FilterMaskIdHigh = 0x0000U;
    filter.FilterMaskIdLow = 0x0000U;
    filter.FilterFIFOAssignment = CAN_RX_FIFO0;
    filter.FilterActivation = ENABLE;
    filter.SlaveStartFilterBank = 14U;

    if (HAL_CAN_ConfigFilter(hcan, &filter) != HAL_OK) {
        return false;
    }

    return true;
}

bool can_driver_init(CAN_HandleTypeDef *hcan)
{
    if (hcan == NULL) {
        return false;
    }

    s_hcan = hcan;
    s_rx_head = 0U;
    s_rx_tail = 0U;
    s_tx_head = 0U;
    s_tx_tail = 0U;
    s_bus_off_pending = false;
    s_init_phase_active = false;
    memset((void *)&s_stats, 0, sizeof(s_stats));

    if (!configure_875k_timing_and_filter(hcan)) {
        return false;
    }

    if (HAL_CAN_Start(hcan) != HAL_OK) {
        return false;
    }

    uint32_t notifications = CAN_IT_RX_FIFO0_MSG_PENDING |
                             CAN_IT_RX_FIFO1_MSG_PENDING |
                             CAN_IT_TX_MAILBOX_EMPTY |
                             CAN_IT_ERROR_WARNING |
                             CAN_IT_ERROR_PASSIVE |
                             CAN_IT_BUSOFF |
                             CAN_IT_LAST_ERROR_CODE |
                             CAN_IT_ERROR;

    if (HAL_CAN_ActivateNotification(hcan, notifications) != HAL_OK) {
        return false;
    }

    return true;
}

static bool send_frame_internal(uint16_t std_id, const uint8_t *data, uint8_t dlc, uint8_t rtr)
{
    if (s_hcan == NULL || dlc > 8U) {
        return false;
    }
    if (dlc > 0U && rtr == CAN_RTR_DATA && data == NULL) {
        return false;
    }

    can_frame_t frame = {0};
    frame.std_id = (uint16_t)(std_id & 0x7FFU);
    frame.dlc = dlc;
    frame.rtr = rtr;
    frame.timestamp = HAL_GetTick();
    if (dlc > 0U && rtr == CAN_RTR_DATA) {
        memcpy(frame.data, data, dlc);
    }

    service_bus_off_nonblocking();

    uint32_t pm = enter_critical();
    bool queue_empty = (s_tx_head == s_tx_tail);
    if (queue_empty && !s_bus_off_pending && transmit_hw_frame(&frame)) {
        exit_critical(pm);
        return true;
    }
    exit_critical(pm);

    /* Bloklamadan TX kuyruguna al; can_process_tx() veya TX kesmesi bosaltir */
    return tx_push_ring(&frame);
}

bool can_config_filter_std(uint8_t bank, uint16_t std_id, uint16_t mask, uint32_t fifo)
{
    if (s_hcan == NULL || bank >= 14U) {
        return false;
    }

    CAN_FilterTypeDef filter = {0};
    filter.FilterBank = bank;
    filter.FilterMode = CAN_FILTERMODE_IDMASK;
    filter.FilterScale = CAN_FILTERSCALE_32BIT;
    filter.FilterIdHigh = (uint32_t)((std_id & 0x7FFU) << 5);
    filter.FilterIdLow = 0x0000U;
    filter.FilterMaskIdHigh = (uint32_t)((mask & 0x7FFU) << 5);
    filter.FilterMaskIdLow = 0x0004U; /* Sadece Standard ID kabul et */
    filter.FilterFIFOAssignment = (fifo == CAN_RX_FIFO1) ? CAN_RX_FIFO1 : CAN_RX_FIFO0;
    filter.FilterActivation = ENABLE;
    filter.SlaveStartFilterBank = 14U;

    return (HAL_CAN_ConfigFilter(s_hcan, &filter) == HAL_OK);
}

bool can_send_frame(uint16_t std_id, const uint8_t *data, uint8_t dlc)
{
    return send_frame_internal(std_id, data, dlc, CAN_RTR_DATA);
}

bool can_send_rtr(uint16_t std_id, uint8_t dlc)
{
    return send_frame_internal(std_id, NULL, dlc, CAN_RTR_REMOTE);
}

bool can_receive_frame(can_frame_t *frame)
{
    if (frame == NULL) {
        return false;
    }

    uint32_t pm = enter_critical();
    if (s_rx_head == s_rx_tail) {
        exit_critical(pm);
        return false;
    }

    *frame = s_rx_ring[s_rx_tail];
    s_rx_tail = next_idx(s_rx_tail, CAN_RX_RING_SIZE);
    exit_critical(pm);
    return true;
}

void can_process_tx(void)
{
    if (s_hcan == NULL) {
        return;
    }

    service_bus_off_nonblocking();

    if (s_bus_off_pending) {
        return;
    }

    while (HAL_CAN_GetTxMailboxesFreeLevel(s_hcan) > 0U) {
        can_frame_t frame = {0};
        if (!tx_peek_ring(&frame)) {
            break;
        }
        if (!transmit_hw_frame(&frame)) {
            /* Donanim kabul etmezse sirayi bozmadan kuyrukta birak ve cik */
            break;
        }
        tx_consume_ring();
    }
}

uint16_t can_rx_available(void)
{
    uint32_t pm = enter_critical();
    uint16_t count = (s_rx_head >= s_rx_tail)
        ? (uint16_t)(s_rx_head - s_rx_tail)
        : (uint16_t)(CAN_RX_RING_SIZE - s_rx_tail + s_rx_head);
    exit_critical(pm);
    return count;
}

uint16_t can_tx_pending(void)
{
    uint32_t pm = enter_critical();
    uint16_t count = (s_tx_head >= s_tx_tail)
        ? (uint16_t)(s_tx_head - s_tx_tail)
        : (uint16_t)(CAN_TX_RING_SIZE - s_tx_tail + s_tx_head);
    exit_critical(pm);
    return count;
}

bool can_is_bus_off(void)
{
    return s_bus_off_pending;
}

void can_get_stats(can_stats_t *out_stats)
{
    if (out_stats == NULL) {
        return;
    }

    uint32_t pm = enter_critical();
    *out_stats = s_stats;
    exit_critical(pm);
}

static void handle_rx_fifo(CAN_HandleTypeDef *hcan, uint32_t fifo)
{
    while (HAL_CAN_GetRxFifoFillLevel(hcan, fifo) > 0U) {
        CAN_RxHeaderTypeDef rx_header = {0};
        uint8_t payload[8] = {0};

        if (HAL_CAN_GetRxMessage(hcan, fifo, &rx_header, payload) != HAL_OK) {
            break;
        }

        if (rx_header.IDE != CAN_ID_STD) {
            continue;
        }

        can_frame_t frame = {0};
        frame.std_id = (uint16_t)(rx_header.StdId & 0x7FFU);
        frame.dlc = (uint8_t)((rx_header.DLC > 8U) ? 8U : rx_header.DLC);
        frame.rtr = rx_header.RTR;
        frame.timestamp = HAL_GetTick();
        if (frame.dlc > 0U && frame.rtr == CAN_RTR_DATA) {
            memcpy(frame.data, payload, frame.dlc);
        }

        rx_push_isr(&frame);
    }
}

void can_driver_rx_fifo0_callback(CAN_HandleTypeDef *hcan)
{
    if (hcan != NULL) {
        handle_rx_fifo(hcan, CAN_RX_FIFO0);
    }
}

void can_driver_rx_fifo1_callback(CAN_HandleTypeDef *hcan)
{
    if (hcan != NULL) {
        handle_rx_fifo(hcan, CAN_RX_FIFO1);
    }
}

void can_driver_tx_complete_callback(CAN_HandleTypeDef *hcan)
{
    if (hcan != NULL) {
        can_process_tx();
    }
}

void can_driver_error_callback(CAN_HandleTypeDef *hcan)
{
    if (hcan == NULL) {
        return;
    }

    uint32_t esr = hcan->Instance->ESR;

    uint32_t pm = enter_critical();
    s_stats.error_count++;
    s_stats.last_error_code = HAL_CAN_GetError(hcan);
    s_stats.tec = (uint8_t)((esr & CAN_ESR_TEC_Msk) >> CAN_ESR_TEC_Pos);
    s_stats.rec = (uint8_t)((esr & CAN_ESR_REC_Msk) >> CAN_ESR_REC_Pos);
    exit_critical(pm);

    if ((esr & CAN_ESR_BOFF) != 0U) {
        s_bus_off_pending = true;
    }
}

/* HAL zayif (weak) callback yonlendirmeleri */
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    can_driver_rx_fifo0_callback(hcan);
}

void HAL_CAN_RxFifo1MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    can_driver_rx_fifo1_callback(hcan);
}

void HAL_CAN_TxMailbox0CompleteCallback(CAN_HandleTypeDef *hcan)
{
    can_driver_tx_complete_callback(hcan);
}

void HAL_CAN_TxMailbox1CompleteCallback(CAN_HandleTypeDef *hcan)
{
    can_driver_tx_complete_callback(hcan);
}

void HAL_CAN_TxMailbox2CompleteCallback(CAN_HandleTypeDef *hcan)
{
    can_driver_tx_complete_callback(hcan);
}

void HAL_CAN_ErrorCallback(CAN_HandleTypeDef *hcan)
{
    can_driver_error_callback(hcan);
}
