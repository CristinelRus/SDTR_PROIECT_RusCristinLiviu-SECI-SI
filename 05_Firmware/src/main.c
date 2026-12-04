#include "board.h"
#include "panel.h"
#include "can_link.h"
#include "ultrasonic.h"
#include "app_logic.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include <stdio.h>
#include <string.h>

#if NODE_SENSOR
enum { APP_TASKS = 2 };
#else
enum { APP_TASKS = 5 };
#endif

typedef struct {
    uint32_t n, min, max;
    double mean, m2;
} Series;

typedef struct {
    Reading reading;
    uint32_t at, lost, duplicates, acknowledged, timeouts, peer_at, timing_at;
    uint16_t rtt_mean, rtt_max, jitter, sensor_us, remote_tx, remote_error;
    bool seen, peer_seen, timing;
    bool close_loss, echo_held, continuous;
    uint32_t last_valid;
    uint32_t diag_at;
    bool diag_seen;
    CanStats can;
} Link;

static Link published;
static Series can_tx_time, can_rx_time, can_jitter;
#if NODE_SENSOR
static Series sensor_time, period_jitter, rtt;
#else
static Series alarm_time, display_time, alarm_jitter;
#endif
static QueueHandle_t display_events;
#if !NODE_SENSOR
static uint32_t cpu_tenths;
static size_t heap_min;
static UBaseType_t stack_min;
#endif
#if NODE_SENSOR
static uint32_t deadline_misses;
static QueueHandle_t measurements;
typedef struct { Reading reading; uint32_t at; } Sample;
#endif

static void record(Series *s, uint32_t value)
{
    taskENTER_CRITICAL();
    if (s->n != UINT32_MAX) {
        if (!s->n || value < s->min) s->min = value;
        if (value > s->max) s->max = value;
        double delta = value - s->mean;
        ++s->n;
        s->mean += delta / s->n;
        s->m2 += delta * (value - s->mean);
    }
    taskEXIT_CRITICAL();
}

#if NODE_SENSOR
static Series series(const Series *s)
{
    taskENTER_CRITICAL();
    Series copy = *s;
    taskEXIT_CRITICAL();
    return copy;
}
#endif

#if !NODE_SENSOR
static Link snapshot(void)
{
    taskENTER_CRITICAL();
    Link link = published;
    taskEXIT_CRITICAL();
    return link;
}
static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}
#else
static void put16(uint8_t *p, uint32_t v)
{
    if (v > UINT16_MAX) v = UINT16_MAX;
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
#endif

#if NODE_SENSOR
static void sensor_task(void *argument)
{
    (void)argument;
    TickType_t next = xTaskGetTickCount();
    uint32_t previous = 0;
    bool started = false;
    uint8_t sequence = 0;
    for (;;) {
        uint32_t time = DWT->CYCCNT;
        if (started) {
            uint32_t period = cycle_delta_us(time, previous);
            record(&period_jitter, period >= 100000 ? period - 100000 : 100000 - period);
        }
        previous = time;
        started = true;
        Sample sample = { ultrasonic_measure(sequence++), HAL_GetTick() };
        record(&sensor_time, cycle_delta_us(DWT->CYCCNT, time));
        xQueueOverwrite(measurements, &sample);
        if (xTaskDelayUntil(&next, pdMS_TO_TICKS(100)) == pdFALSE) {
            taskENTER_CRITICAL();
            ++deadline_misses;
            taskEXIT_CRITICAL();
            next = xTaskGetTickCount();
        }
    }
}
#endif

static bool send_frame(const CanFrame *frame)
{
    uint32_t start = DWT->CYCCNT;
    bool sent = can_link_send(frame);
    record(&can_tx_time, cycle_delta_us(DWT->CYCCNT, start));
    return sent;
}

static void record_period(Series *stat, uint32_t *previous, bool *seen, uint32_t period)
{
    uint32_t now = DWT->CYCCNT;
    if (*seen) {
        uint32_t duration = cycle_delta_us(now, *previous);
        record(stat, duration > period ? duration - period : period - duration);
    }
    *previous = now;
    *seen = true;
}

static void can_task(void *argument)
{
    (void)argument;
    bool ready = false;
    uint32_t last_attempt = HAL_GetTick() - 1000u;
    TickType_t next = xTaskGetTickCount();
    Link link = {0};
    uint32_t previous = 0;
    bool started = false;
    uint32_t last_diag = HAL_GetTick();
#if NODE_SENSOR
    bool awaiting = false;
    uint32_t queued_at = 0, queued_cycles = 0;
    uint8_t sequence = 0;
    bool timing_due = false;
#else
    EchoFilter echo = {0};
    ReceiveState rx = {0};
#endif
    for (;;) {
        uint32_t now = HAL_GetTick();
        record_period(&can_jitter, &previous, &started, 2000);
        if (!ready && now - last_attempt >= 1000u) {
            last_attempt = now;
            ready = can_link_init();
            now = HAL_GetTick();
            next = xTaskGetTickCount();
        }
        if (ready) can_link_poll();
#if NODE_SENSOR
        if (awaiting && now - queued_at >= 100u) {
            ++link.timeouts;
            awaiting = false;
        }
#endif
        CanFrame frame;
        for (unsigned i = 0; i < 4; ++i) {
            uint32_t start = DWT->CYCCNT;
            if (!ready || !can_link_receive(&frame)) break;
            if (!frame.len || frame.data[0] != 1) {
                ++can_stats.invalid;
                continue;
            }
#if NODE_SENSOR
            if (frame.id == CAN_ACK_ID && frame.len == 2) {
                if (awaiting && frame.data[1] == sequence) {
                    awaiting = false;
                    ++link.acknowledged;
                    link.peer_seen = true;
                    link.peer_at = now;
                    record(&rtt, cycle_delta_us(start, queued_cycles));
                } else ++link.duplicates;
            } else if (frame.id == CAN_HEARTBEAT_ID && frame.len == 2 && frame.data[1] <= 1) {
                link.peer_seen = true;
                link.peer_at = now;
            } else ++can_stats.invalid;
#else
            if (frame.id == CAN_DISTANCE_ID) {
                Reading reading;
                if (!reading_decode(frame.data, frame.len, &reading)) {
                    ++can_stats.invalid;
                    continue;
                }
                bool recent = rx.seen && now - rx.last_ms < RANGE_TIMEOUT_MS;
                uint8_t advance = (uint8_t)(reading.sequence - rx.last_sequence);
                if (!receive_fresh(&rx, reading.sequence, now)) {
                    ++link.duplicates;
                    continue;
                }
                if (!recent) echo = (EchoFilter){0};
                link.reading = filter_echo(&echo, reading, now);
                link.continuous = echo.continuous;
                link.last_valid = echo.last_valid;
                link.close_loss = echo.close_loss;
                link.echo_held = reading.status == RANGE_FAULT && link.reading.status != RANGE_FAULT;
                link.seen = true;
                link.at = now;
                if (recent && advance > 1) link.lost += advance - 1;
                CanFrame ack = { CAN_ACK_ID, 2, {1, reading.sequence} };
                send_frame(&ack);
            } else if (frame.id == CAN_DIAG_ID && frame.len == 7) {
                link.remote_tx = get16(frame.data + 1);
                link.remote_error = get16(frame.data + 3);
                link.diag_seen = true;
                link.diag_at = now;
                link.sensor_us = get16(frame.data + 5);
            } else if (frame.id == CAN_TIMING_ID && frame.len == 8 && frame.data[1] <= 1) {
                link.timing = frame.data[1] != 0;
                link.timing_at = now;
                link.rtt_mean = get16(frame.data + 2);
                link.rtt_max = get16(frame.data + 4);
                link.jitter = get16(frame.data + 6);
            } else {
                ++can_stats.invalid;
                continue;
            }
#endif
            ++can_stats.received;
            record(&can_rx_time, cycle_delta_us(DWT->CYCCNT, start));
        }
#if NODE_SENSOR
        Sample sample;
        if (xQueueReceive(measurements, &sample, 0) == pdPASS) {
            link.reading = sample.reading;
            link.at = sample.at;
            link.seen = true;
            CanFrame data = { CAN_DISTANCE_ID, CAN_DISTANCE_LENGTH, {0} };
            reading_encode(sample.reading, data.data);
            uint32_t stamp = DWT->CYCCNT;
            if (ready && send_frame(&data)) {
                if (awaiting) ++link.timeouts;
                awaiting = true;
                sequence = sample.reading.sequence;
                queued_at = now;
                queued_cycles = stamp;
            }
        }
#endif
        if (ready && now - last_diag >= 1000u) {
            last_diag = now;
#if NODE_SENSOR
            Series t = series(&sensor_time);
            CanFrame diag = { CAN_DIAG_ID, 7, {1} };
            put16(diag.data + 1, can_stats.transmitted);
            put16(diag.data + 3, can_stats.failed + can_stats.invalid + can_stats.overflow);
            put16(diag.data + 5, (uint32_t)t.mean);
            send_frame(&diag);
            timing_due = true;
#else
            CanFrame beat = { CAN_HEARTBEAT_ID, 2, {1, rx.seen && now - rx.last_ms < RANGE_TIMEOUT_MS} };
            send_frame(&beat);
#endif
        }
#if NODE_SENSOR
        if (timing_due && now - last_diag >= 6) {
            Series rt = series(&rtt), j = series(&period_jitter);
            CanFrame timing = { CAN_TIMING_ID, 8, {1, rt.n != 0} };
            put16(timing.data + 2, (uint32_t)rt.mean);
            put16(timing.data + 4, rt.max);
            put16(timing.data + 6, (uint32_t)j.mean);
            send_frame(&timing);
            timing_due = false;
        }
#endif
        link.can = can_stats;
        taskENTER_CRITICAL();
        published = link;
        taskEXIT_CRITICAL();
        bool online = NODE_SENSOR ? link.peer_seen && now - link.peer_at < 1500 :
                                     link.seen && now - link.at < RANGE_TIMEOUT_MS;
        board_status(online);
        xTaskDelayUntil(&next, pdMS_TO_TICKS(2));
    }
}

#if !NODE_SENSOR
static const char *const status_text[] = {"LIBER", "ATENTIE", "STOP", "FARA ECOU", "FARA LEGATURA"};

static volatile bool buzzer_muted;

static void alarm_task(void *argument)
{
    (void)argument;
    ProximityTone tone = {0};
    uint8_t state = CAN_OFFLINE;
    bool waiting_for_first = true;
    uint32_t entered = HAL_GetTick(), previous = 0;
    bool started = false;
    TickType_t next = xTaskGetTickCount();
    for (;;) {
        uint32_t begin = DWT->CYCCNT;
        record_period(&alarm_jitter, &previous, &started, 10000);
        Link link = snapshot();
        uint32_t now = HAL_GetTick();
        uint8_t current = link_status(link.seen, now - link.at, link.reading.status);
        if (state != current) { state = current; entered = now; }
        uint32_t elapsed = now - entered;
        if (state != CAN_OFFLINE) waiting_for_first = false;
        bool audible;
        if (buzzer_muted || state == CAN_OFFLINE) {
            tone = (ProximityTone){0};
            audible = !buzzer_muted && !waiting_for_first && alarm_level(state, elapsed);
        } else if (link.continuous && now - link.last_valid < 300u) {
            tone = (ProximityTone){0};
            audible = true;
        } else {
            audible = proximity_level(&tone, link.reading.mm, now);
        }
        board_alarm(audible);
        record(&alarm_time, cycle_delta_us(DWT->CYCCNT, begin));
        xTaskDelayUntil(&next, pdMS_TO_TICKS(10));
    }
}
static void input_task(void *argument)
{
    (void)argument;
    Button button = BUTTON_INITIAL;
    TickType_t next = xTaskGetTickCount();
    for (;;) {
        Link link = snapshot();
        uint32_t now = HAL_GetTick();
        uint8_t status = link_status(link.seen, now - link.at, link.reading.status);
        if (button_sample(&button, panel_pressed(), now, status)) {
            buzzer_muted = button.view.muted;
            xQueueOverwrite(display_events, &button.view);
        }
        xTaskDelayUntil(&next, pdMS_TO_TICKS(10));
    }
}
#define ROW(n, ...) snprintf(view.rows[n], sizeof view.rows[n], __VA_ARGS__)
static void display_task(void *argument)
{
    (void)argument;
    MenuView menu = {0};
    static const char *const titles[PAGE_COUNT] = {"DISTANTA", "LEGATURA", "PERFORMANTA", "FREERTOS", "DIAGNOSTIC", "SUNET"};
    for (;;) {
        uint32_t begin = DWT->CYCCNT;
        Link link = snapshot();
        uint32_t now = HAL_GetTick();
        uint8_t status = link_status(link.seen, now - link.at, link.reading.status);
        bool waiting = !link.seen && now < RANGE_TIMEOUT_MS;
        unsigned page = menu.page;
        PanelView view = { .home = page == 0, .muted = menu.muted, .highlighted_status = !waiting && status >= RANGE_STOP };
        if (page) ROW(0, "%s", titles[page]);
        else ROW(0, "DISTANTA CM");
        size_t title_len = strlen(view.rows[0]);
        memset(view.rows[0] + title_len, ' ', 12u - title_len);
        if (page) snprintf(view.rows[0] + 12, sizeof view.rows[0] - 12, "%cS %c/6",
                           (int)('0' + menu_seconds(menu, now)), (int)('1' + page));
        else memcpy(view.rows[0] + 12, "   1/6", 7);
        ROW(6, "%s", waiting ? "ASTEPT STM1" : status == RANGE_FAULT && link.close_loss ? "ECOU PIERDUT" : status_text[status]);
        ROW(7, "SCURT: MENIU");
        switch (page) {
        case SOUND_PAGE:
            ROW(2, "AVERTIZOR %s", menu.muted ? "OPRIT" : "PORNIT");
            ROW(4, "TINE: %s", menu.muted ? "PORNESTE" : "OPRESTE");
            ROW(7, "APASA: ACASA");
            break;
        case 0:
            if (status == CAN_OFFLINE) ROW(1, "ASTEPT DATE");
            else if (status == RANGE_FAULT && link.close_loss) ROW(1, "POSIBIL ACOPERIT");
            else if (link.echo_held) ROW(1, "ECOU INSTABIL");
            else if (status == RANGE_FAULT) ROW(1, "ASTEPT ECOU");
            else ROW(1, "VECHIME %lu MS", (unsigned long)(now - link.at));
            if (status < RANGE_FAULT) {
                unsigned mm = link.reading.mm;
                snprintf(view.distance, sizeof view.distance, "%u.%u", mm / 10 % 1000u, mm % 10);
                view.proximity = mm >= 600 ? 0 : (uint8_t)((600 - mm) / 6);
            } else {
                strcpy(view.distance, "--");
                view.proximity = 255;
            }
            break;
        case 1:
            ROW(1, "%s", status == CAN_OFFLINE ? "ASTEPT STM1" : "STM1 ACTIV");
            ROW(2, "RX %lu", (unsigned long)(link.can.received));
            if (link.seen) ROW(3, "VARSTA %lu MS", (unsigned long)(now - link.at));
            ROW(4, "ERORI %lu", (unsigned long)(link.can.failed + link.can.invalid + link.can.overflow));
            ROW(5, "MAG DEZACT %lu", (unsigned long)link.can.bus_off_events);
            break;
        case 2:
            if (status == CAN_OFFLINE) {
                ROW(1, "ASTEPT STM1");
                break;
            }
            ROW(1, "VARSTA %lu MS", (unsigned long)(now - link.at));
            if (link.diag_seen && now - link.diag_at < 2500u)
                ROW(2, "SENZ MED %u US", link.sensor_us);
            else ROW(2, "SENZ MED --");
            if (link.timing && now - link.timing_at < 2500u)
                ROW(3, "RTT MED %u US", link.rtt_mean);
            else ROW(3, "RTT MED --");
            break;
        case 3: {
            taskENTER_CRITICAL();
            uint32_t cpu = cpu_tenths;
            size_t heap = heap_min;
            UBaseType_t stack = stack_min;
            taskEXIT_CRITICAL();
            ROW(1, "SARCINI %u", APP_TASKS);
            if (heap) {
                ROW(2, "CPU %lu.%lu%%", (unsigned long)(cpu / 10), (unsigned long)(cpu % 10));
                ROW(3, "HEAP MIN %u B", (unsigned)heap);
                ROW(4, "STIVA MIN %u W", (unsigned)stack);
            } else {
                ROW(2, "CPU --");
                ROW(3, "HEAP MIN --");
                ROW(4, "STIVA MIN --");
            }
            break;
        }
        default:
            ROW(1, "TIMP %lu S", (unsigned long)(now / 1000));
            ROW(2, "STM1 %s", status == CAN_OFFLINE ? "--" : "OK");
            ROW(3, "STM2 OK");
            ROW(4, "VERSIUNE CAN 1.0");
            break;
        }
        if (panel_draw(&view)) record(&display_time, cycle_delta_us(DWT->CYCCNT, begin));
        xQueueReceive(display_events, &menu, pdMS_TO_TICKS(100));
    }
}
#endif

#if !NODE_SENSOR
static void diagnostics_task(void *argument)
{
    (void)argument;
    uint32_t last = HAL_GetTick();
    uint64_t previous_total = 0, previous_idle = 0;
    for (;;) {
        uint32_t now = HAL_GetTick();
        if (now - last >= 1000) {
            last = now;
            TaskStatus_t tasks[APP_TASKS + 1];
            uint64_t total = 0;
            UBaseType_t count = uxTaskGetSystemState(tasks, APP_TASKS + 1, &total);
            TaskHandle_t idle = xTaskGetIdleTaskHandle();
            uint64_t idle_ticks = 0;
            UBaseType_t min_stack = UINT16_MAX;
            for (UBaseType_t i = 0; i < count; ++i) {
                if (tasks[i].xHandle == idle) idle_ticks = tasks[i].ulRunTimeCounter;
                if (tasks[i].usStackHighWaterMark < min_stack) min_stack = tasks[i].usStackHighWaterMark;
            }
            uint64_t window = total - previous_total, idle_window = idle_ticks - previous_idle;
            uint32_t load = window && idle_window <= window ? (uint32_t)((window-idle_window)*1000/window) : 0;
            previous_total = total;
            previous_idle = idle_ticks;
            taskENTER_CRITICAL();
            stack_min = min_stack;
            heap_min = xPortGetMinimumEverFreeHeapSize();
            cpu_tenths = load;
            taskEXIT_CRITICAL();
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
#endif

static void start_task(TaskFunction_t fn, const char *name, unsigned stack, unsigned priority)
{
    if (xTaskCreate(fn, name, stack, NULL, priority, NULL) != pdPASS) board_panic(FAULT_MEMORY);
}

int main(void)
{
    board_init();
#if NODE_SENSOR
    (void)display_events;
    measurements = xQueueCreate(1, sizeof(Sample));
    if (!measurements) board_panic(FAULT_MEMORY);
    ultrasonic_init();
    start_task(sensor_task, "Senzor", 192, 4);
#else
    display_events = xQueueCreate(1, sizeof(MenuView));
    if (!display_events) board_panic(FAULT_MEMORY);
    start_task(alarm_task, "Alarm", 192, 3);
    start_task(input_task, "Buton", 128, 2);
    start_task(display_task, "OLED", 320, 1);
#endif
    start_task(can_task, "Legatura", 384, NODE_SENSOR ? 3 : 4);
#if !NODE_SENSOR
    start_task(diagnostics_task, "Diagnostic", 256, 1);
#endif
    vTaskStartScheduler();
    board_panic(FAULT_MEMORY);
    return 1;
}
