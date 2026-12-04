#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { OLED_ROWS=8, OLED_COLS=18 };
typedef struct {
    char rows[OLED_ROWS][OLED_COLS + 1];
    char distance[6];
    uint8_t proximity;
    bool home, muted;
    bool highlighted_status;
} PanelView;
uint8_t panel_last_address(void);
bool panel_pressed(void);
bool panel_draw(const PanelView *view);
void panel_pixels(const PanelView *view, unsigned page, uint8_t pixels[128]);
