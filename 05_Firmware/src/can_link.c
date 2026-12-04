#include "board.h"
#include "can_link.h"
static CAN_HandleTypeDef handle;
CanStats can_stats;
bool can_link_init(void)
{
    __HAL_RCC_CAN1_CLK_ENABLE();
    __HAL_RCC_CAN1_FORCE_RESET();
    __HAL_RCC_CAN1_RELEASE_RESET();
    __HAL_AFIO_REMAP_CAN1_2();
    GPIO_InitTypeDef pin = {0};
    pin.Pin = CAN_TX_PIN; pin.Mode = GPIO_MODE_AF_PP; pin.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &pin);
    pin.Pin = CAN_RX_PIN; pin.Mode = GPIO_MODE_INPUT; pin.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOB, &pin);
    handle.Instance = CAN1;
    handle.Init.Prescaler = 4;
    handle.Init.Mode = CAN_MODE_NORMAL;
    handle.Init.SyncJumpWidth = CAN_SJW_1TQ;
    handle.Init.TimeSeg1 = CAN_BS1_15TQ;
    handle.Init.TimeSeg2 = CAN_BS2_2TQ;
    handle.Init.AutoBusOff = ENABLE;
    /* Pastrez doar citirea curenta daca magistrala nu poate confirma transmisia. */
    handle.Init.AutoRetransmission = DISABLE;
    handle.Init.ReceiveFifoLocked = DISABLE;
    handle.Init.TransmitFifoPriority = ENABLE;
    if (HAL_CAN_Init(&handle) != HAL_OK)
        return false;
    CAN_FilterTypeDef filter = {0};
    filter.FilterMode = CAN_FILTERMODE_IDLIST;
    filter.FilterScale = CAN_FILTERSCALE_16BIT;
#if NODE_SENSOR
    filter.FilterIdHigh = CAN_ACK_ID << 5;
    filter.FilterIdLow = CAN_HEARTBEAT_ID << 5;
    filter.FilterMaskIdHigh = filter.FilterIdHigh;
#else
    filter.FilterIdHigh = CAN_DISTANCE_ID << 5;
    filter.FilterIdLow = CAN_DIAG_ID << 5;
    filter.FilterMaskIdHigh = CAN_TIMING_ID << 5;
#endif
    filter.FilterMaskIdLow = filter.FilterIdHigh;
    filter.FilterFIFOAssignment = CAN_FILTER_FIFO0;
    filter.FilterActivation = ENABLE;
    filter.SlaveStartFilterBank = 14;
    return HAL_CAN_ConfigFilter(&handle, &filter) == HAL_OK && HAL_CAN_Start(&handle) == HAL_OK;
}
static uint8_t pending;
static uint32_t started[3];
void can_link_poll(void)
{
    static uint32_t previous;
    uint32_t esr = CAN1->ESR;
    if ((esr & ~previous) & CAN_ESR_BOFF) ++can_stats.bus_off_events;
    if ((esr & ~previous) & CAN_ESR_EPVF) ++can_stats.passive_events;
    previous = esr;
    if ((esr & CAN_ESR_LEC) == (3u << CAN_ESR_LEC_Pos)) ++can_stats.ack_errors;
    if (esr & CAN_ESR_LEC) CAN1->ESR = 7u << CAN_ESR_LEC_Pos;
    if (CAN1->RF0R & CAN_RF0R_FOVR0) {
        CAN1->RF0R = CAN_RF0R_FOVR0;
        ++can_stats.overflow;
    }
    uint32_t tsr = CAN1->TSR;
    for (unsigned i = 0; i < 3; ++i) {
        unsigned shift = 8u * i;
        if (!(pending & (1u << i))) continue;
        if ((tsr >> shift) & CAN_TSR_RQCP0) {
            if ((tsr >> shift) & CAN_TSR_TXOK0) ++can_stats.transmitted;
            else {
                ++can_stats.failed;
                if ((tsr >> shift) & CAN_TSR_ALST0) ++can_stats.arbitration;
            }
            CAN1->TSR = CAN_TSR_RQCP0 << shift;
            pending &= ~(1u << i);
        } else if (HAL_GetTick() - started[i] >= 25u) {
            CAN1->TSR = CAN_TSR_ABRQ0 << shift;
        }
    }
}
bool can_link_send(const CanFrame *frame)
{
    can_link_poll();
    unsigned slot = (CAN1->TSR & CAN_TSR_CODE) >> CAN_TSR_CODE_Pos;
    if ((CAN1->ESR & CAN_ESR_BOFF) || slot >= 3 || pending ||
        HAL_CAN_GetTxMailboxesFreeLevel(&handle) == 0) {
        ++can_stats.dropped;
        return false;
    }
    CAN_TxHeaderTypeDef header = {
        .StdId = frame->id, .IDE = CAN_ID_STD, .RTR = CAN_RTR_DATA, .DLC = frame->len
    };
    uint32_t mailbox;
    if (HAL_CAN_AddTxMessage(&handle, &header, frame->data, &mailbox) != HAL_OK) {
        ++can_stats.dropped;
        return false;
    }
    pending |= (uint8_t)mailbox;
    started[mailbox == 1 ? 0 : mailbox == 2 ? 1 : 2] = HAL_GetTick();
    ++can_stats.queued;
    return true;
}
bool can_link_receive(CanFrame *frame)
{
    if (!HAL_CAN_GetRxFifoFillLevel(&handle, CAN_RX_FIFO0)) return false;
    CAN_RxHeaderTypeDef header;
    if (HAL_CAN_GetRxMessage(&handle, CAN_RX_FIFO0, &header, frame->data) != HAL_OK) return false;
    frame->id = header.StdId;
    frame->len = header.DLC;
    if (header.IDE != CAN_ID_STD || header.RTR != CAN_RTR_DATA || frame->len > 8)
        frame->len = 0;
    return true;
}
