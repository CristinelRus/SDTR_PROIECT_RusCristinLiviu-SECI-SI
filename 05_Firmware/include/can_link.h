#pragma once
#include "protocol.h"
enum { CAN_ACK_ID=0x322, CAN_DIAG_ID=0x323, CAN_HEARTBEAT_ID=0x324, CAN_TIMING_ID=0x325 };
typedef struct { uint16_t id; uint8_t len, data[8]; } CanFrame;
typedef struct {
    uint32_t queued, transmitted, failed, dropped, received, invalid;
    uint32_t bus_off_events, passive_events, overflow, arbitration, ack_errors;
} CanStats;
bool can_link_init(void);
void can_link_poll(void);
bool can_link_send(const CanFrame *frame);
bool can_link_receive(CanFrame *frame);
extern CanStats can_stats;
