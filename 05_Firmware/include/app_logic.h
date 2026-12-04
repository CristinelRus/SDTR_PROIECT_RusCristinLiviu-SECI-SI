#pragma once
#include "protocol.h"
enum { CAN_OFFLINE = 4, SOUND_PAGE = 5, PAGE_COUNT = 6, MENU_RETURN_MS = 8000, BUTTON_HOLD_MS = 700 };
typedef struct { uint8_t page; uint32_t last_action; bool muted; } MenuView;
typedef struct {
    MenuView view;
    uint32_t pressed_at;
    uint8_t samples, last_status;
    bool held, ignore_release;
} Button;
/* Activez butonul după prima eliberare stabilă. */
#define BUTTON_INITIAL { .held = true, .ignore_release = true, .last_status = CAN_OFFLINE }
bool button_sample(Button *button, bool pressed, uint32_t now, uint8_t status);
unsigned menu_seconds(MenuView view, uint32_t now);
bool alarm_level(uint8_t state, uint32_t elapsed_ms);
uint8_t link_status(bool seen, uint32_t age_ms, uint8_t status);
uint32_t cycle_delta_us(uint32_t newer, uint32_t older);

typedef struct { bool stopped, pending; uint8_t sequence; } StopFilter;
uint8_t monitor_status(StopFilter *filter, Reading reading);

typedef struct { uint32_t start, updated; unsigned phase; bool active; } ProximityTone;
bool proximity_level(ProximityTone *tone, uint16_t mm, uint32_t now);

typedef struct {
    uint16_t window[3];
    uint8_t count, slot, miss_history, sequence;
    bool seen, close_loss, continuous;
    uint8_t confirmations;
    uint32_t last_valid;
    Reading output;
} EchoFilter;
Reading filter_echo(EchoFilter *filter, Reading input, uint32_t at);
