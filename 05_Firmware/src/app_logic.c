#include "app_logic.h"

unsigned menu_seconds(MenuView view, uint32_t now)
{
    uint32_t elapsed = now - view.last_action;
    return view.page && elapsed < MENU_RETURN_MS ? (MENU_RETURN_MS - elapsed + 999u) / 1000u : 0u;
}

static void toggle_sound(MenuView *view, uint32_t now)
{
    view->muted = !view->muted;
    view->page = SOUND_PAGE;
    view->last_action = now;
}

bool button_sample(Button *b, bool pressed, uint32_t now, uint8_t status)
{
    bool force_home = (status >= RANGE_STOP && status != b->last_status) ||
                      (b->view.page && !menu_seconds(b->view, now));
    b->last_status = status;
    bool was_muted = b->view.muted;
    uint8_t previous = b->view.page;
    if (force_home) {
        b->view.page = 0;
        if (b->held || pressed) b->ignore_release = true;
    }

    if (pressed == b->held) {
        b->samples = 0;
    } else if (++b->samples >= 3) {
        b->samples = 0;
        b->held = pressed;
        if (pressed) b->pressed_at = now;
        else {
            if (!b->ignore_release) {
                if (now - b->pressed_at >= BUTTON_HOLD_MS) toggle_sound(&b->view, now);
                else {
                    b->view.page = (b->view.page + 1u) % PAGE_COUNT;
                    b->view.last_action = now;
                }
            }
            b->ignore_release = false;
        }
    }

    if (b->held && pressed && !b->ignore_release && now - b->pressed_at >= BUTTON_HOLD_MS) {
        toggle_sound(&b->view, now);
        b->ignore_release = true;
    }
    return previous != b->view.page || was_muted != b->view.muted;
}

bool alarm_level(uint8_t state, uint32_t ms)
{
    return state == CAN_OFFLINE && (ms < 70u || (ms >= 200u && ms < 270u));
}

uint8_t link_status(bool seen, uint32_t age_ms, uint8_t status)
{
    return seen && age_ms < RANGE_TIMEOUT_MS ? status : CAN_OFFLINE;
}

uint32_t cycle_delta_us(uint32_t newer, uint32_t older)
{
    return (uint32_t)(newer - older) / 72u;
}

uint8_t monitor_status(StopFilter *filter, Reading reading)
{
    if (reading.status == RANGE_FAULT || reading.mm >= 180u) {
        *filter = (StopFilter){0};
        return reading.status == RANGE_STOP ? RANGE_NEAR : reading.status;
    }
    if (reading.mm < 150u) {
        if (filter->pending && (uint8_t)(reading.sequence - filter->sequence) == 1u)
            filter->stopped = true;
        filter->pending = true;
        filter->sequence = reading.sequence;
    } else filter->pending = false;
    return filter->stopped ? RANGE_STOP : RANGE_NEAR;
}

bool proximity_level(ProximityTone *tone, uint16_t mm, uint32_t now)
{
    if (mm > 450u) {
        *tone = (ProximityTone){0};
        return false;
    }
    unsigned period = 160u;
    if (mm >= 300u) period = 500u + (mm - 300u) * 500u / 150u;
    else if (mm >= 150u) period = 250u + (mm - 150u) * 250u / 150u;
    else if (mm >= 80u) period = 167u + (mm - 80u) * 83u / 70u;
    else if (mm >= 50u) period += (mm - 50u) * 7u / 30u;

    if (!tone->active) {
        tone->active = true;
        tone->start = now;
    } else {
        unsigned dt = now - tone->updated;
        tone->phase += (dt > period ? period : dt) * 65536u / period;
        if (tone->phase >= 65536u) {
            tone->phase -= 65536u;
            tone->start = now;
        }
    }
    tone->updated = now;
    return now - tone->start < 70u;
}

static uint16_t median3(uint16_t a, uint16_t b, uint16_t c)
{
    if (a > b) { uint16_t tmp = a; a = b; b = tmp; }
    if (c < a) return a;
    return c > b ? b : c;
}

Reading filter_echo(EchoFilter *f, Reading in, uint32_t at)
{
    if (f->seen && in.sequence == f->sequence) return f->output;
    if (!f->seen) f->output = (Reading){UINT16_MAX, RANGE_FAULT, in.sequence};
    if (at - f->last_valid >= 300u) f->continuous = false;
    if (!f->seen || (uint8_t)(in.sequence - f->sequence) != 1u)
        f->confirmations = 0;
    if (in.status == RANGE_FAULT) {
        f->confirmations = 0;
    } else {
        f->last_valid = at;
        bool crossing = f->continuous ? in.mm >= 70u : in.mm <= 50u;
        f->confirmations = crossing ? f->confirmations + 1u : 0u;
        if (f->confirmations == 2u) {
            f->continuous = !f->continuous;
            f->confirmations = 0;
        }
    }
    f->seen = true;
    f->sequence = in.sequence;
    f->output.sequence = in.sequence;
    f->miss_history = ((f->miss_history << 1) | (in.status == RANGE_FAULT)) & 7u;
    if (in.status == RANGE_FAULT) {
        if ((f->miss_history & 6u) || f->output.status == RANGE_FAULT) {
            if (f->output.status != RANGE_FAULT) f->close_loss = f->output.mm < 150u;
            f->count = f->slot = 0;
            f->output = (Reading){UINT16_MAX, RANGE_FAULT, in.sequence};
        }
        return f->output;
    }
    f->window[f->slot] = in.mm;
    f->slot = (f->slot + 1u) % 3u;
    if (f->count < 3) ++f->count;
    if (f->count < 2) return f->output;
    uint16_t mm = f->count == 2 ? (f->window[0] > f->window[1] ? f->window[0] : f->window[1])
                                : median3(f->window[0], f->window[1], f->window[2]);
    uint16_t stop = f->output.status == RANGE_STOP ? 180u : 150u;
    uint16_t clear = f->output.status == RANGE_NEAR ? 620u : 600u;
    f->output = (Reading){mm, mm < stop ? RANGE_STOP : mm < clear ? RANGE_NEAR : RANGE_CLEAR, in.sequence};
    f->close_loss = false;
    return f->output;
}
