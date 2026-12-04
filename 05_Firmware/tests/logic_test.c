#include "app_logic.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    assert(reading_from_pulse(0, 0).status == RANGE_FAULT);
    assert(reading_from_pulse(115, 0).status == RANGE_FAULT);
    assert(reading_from_pulse(116, 0).mm == 20);
    assert(reading_from_pulse(23324, 0).mm == 4000);
    assert(reading_from_pulse(23325, 0).status == RANGE_FAULT);
    assert(reading_from_pulse(1454, 0).status == RANGE_STOP);
    assert(reading_from_pulse(1455, 0).status == RANGE_NEAR);
    assert(reading_from_pulse(3495, 0).status == RANGE_NEAR);
    assert(reading_from_pulse(3496, 0).status == RANGE_CLEAR);
    uint16_t rise = 65000, fall = 464;
    assert(reading_from_pulse((uint16_t)(fall - rise), 0).mm == 172);

    uint8_t bytes[CAN_DISTANCE_LENGTH];
    Reading read = {0};
    reading_encode((Reading){250, RANGE_NEAR, 255}, bytes);
    assert(reading_decode(bytes, sizeof bytes, &read) && read.sequence == 255 && read.mm == 250);
    assert(!reading_decode(bytes, sizeof bytes - 1, &read));
    bytes[0] = 2;
    assert(!reading_decode(bytes, sizeof bytes, &read));
    bytes[0] = 1;
    bytes[4] = RANGE_CLEAR;
    assert(!reading_decode(bytes, sizeof bytes, &read));
    reading_encode(reading_from_pulse(0, 9), bytes);
    assert(reading_decode(bytes, sizeof bytes, &read) && read.status == RANGE_FAULT);

    ReceiveState rx = {0};
    assert(receive_fresh(&rx, 255, UINT32_MAX - 50u));
    assert(receive_fresh(&rx, 0, 49));
    assert(!receive_fresh(&rx, 0, 150));
    assert(!receive_fresh(&rx, 255, 160));
    assert(receive_fresh(&rx, 255, 549));
    assert(link_status(false, 0, RANGE_CLEAR) == CAN_OFFLINE);
    assert(link_status(true, 499, RANGE_STOP) == RANGE_STOP);
    assert(link_status(true, 500, RANGE_STOP) == CAN_OFFLINE);
    assert(link_status(true, 0, RANGE_NEAR) == RANGE_NEAR);
    assert(cycle_delta_us(7199, UINT32_MAX) == 100);
    assert(cycle_delta_us(7200000, 0) == 100000);

    StopFilter sf = {0};
    assert(monitor_status(&sf,(Reading){149,RANGE_STOP,255}) == RANGE_NEAR);
    assert(monitor_status(&sf,(Reading){149,RANGE_STOP,255}) == RANGE_NEAR);
    assert(monitor_status(&sf,(Reading){149,RANGE_STOP,0}) == RANGE_STOP);
    assert(monitor_status(&sf,(Reading){179,RANGE_STOP,1}) == RANGE_STOP);
    assert(monitor_status(&sf,(Reading){180,RANGE_STOP,2}) == RANGE_NEAR);
    Button button = BUTTON_INITIAL;
    for (unsigned t = 0; t <= 1000; t += 10)
        assert(!button_sample(&button, true, t, RANGE_CLEAR));
    assert(!button_sample(&button, false, 1010, RANGE_CLEAR));
    assert(!button_sample(&button, false, 1020, RANGE_CLEAR));
    assert(!button_sample(&button, false, 1030, RANGE_CLEAR));
    for (unsigned page = 1; page <= PAGE_COUNT; ++page) {
        uint32_t time = 1100 + 180 * page;
        assert(!button_sample(&button, true, time, RANGE_CLEAR));
        assert(!button_sample(&button, false, time + 10, RANGE_CLEAR));
        for (unsigned i = 0; i < 3; ++i)
            assert(!button_sample(&button, true, time + 20 + i * 10, RANGE_CLEAR));
        assert(!button_sample(&button, false, time + 90, RANGE_CLEAR));
        assert(!button_sample(&button, false, time + 100, RANGE_CLEAR));
        assert(button_sample(&button, false, time + 110, RANGE_CLEAR));
        assert(button.view.page == page % PAGE_COUNT);
    }
    button.view = (MenuView){1, UINT32_MAX - 2000, false};
    assert(menu_seconds(button.view, UINT32_MAX - 2000) == 8);
    assert(menu_seconds(button.view, 5998) == 1);
    assert(button_sample(&button, false, 5999, RANGE_CLEAR));
    assert(button.view.page == 0);

    button.view = (MenuView){3, 6000, false};
    assert(!button_sample(&button, true, 6100, RANGE_CLEAR));
    assert(!button_sample(&button, true, 6110, RANGE_CLEAR));
    assert(!button_sample(&button, true, 6120, RANGE_CLEAR));
    assert(!button_sample(&button, true, 6819, RANGE_CLEAR));
    assert(button_sample(&button, true, 6820, RANGE_CLEAR));
    assert(button.view.page == SOUND_PAGE && button.view.muted);
    assert(!button_sample(&button, true, 6900, RANGE_CLEAR));
    for (unsigned i = 0; i < 3; ++i)
        assert(!button_sample(&button, false, 7000 + i * 10, RANGE_CLEAR));

    for (unsigned t = 7030; t <= 7050; t += 10)
        assert(!button_sample(&button, true, t, RANGE_CLEAR));
    assert(button_sample(&button, true, 7750, RANGE_CLEAR));
    assert(button.view.page == SOUND_PAGE && !button.view.muted);
    for (unsigned t = 7760; t <= 7780; t += 10)
        assert(!button_sample(&button, false, t, RANGE_CLEAR));
    button.view = (MenuView){2, 7100, false};
    assert(!button_sample(&button, true, 7130, RANGE_NEAR));
    assert(button_sample(&button, true, 7140, RANGE_STOP));
    assert(!button_sample(&button, true, 7150, RANGE_STOP));
    for (unsigned i = 0; i < 3; ++i)
        assert(!button_sample(&button, false, 7200 + i * 10, RANGE_STOP));
    assert(button.view.page == 0);
    for (unsigned i = 0; i < 3; ++i)
        assert(!button_sample(&button, true, 7300 + i * 10, RANGE_STOP));
    assert(!button_sample(&button, false, 7400, RANGE_STOP));
    assert(!button_sample(&button, false, 7410, RANGE_STOP));
    assert(button_sample(&button, false, 7420, RANGE_STOP));
    assert(button.view.page == 1);
    assert(button_sample(&button, false, 7430, CAN_OFFLINE));
    assert(button.view.page == 0);
    assert(!button_sample(&button, false, 7500, RANGE_CLEAR));
    assert(button.view.page == 0);
    assert(!alarm_level(RANGE_CLEAR, 0));
    for (unsigned mm = 20; mm <= 450; ++mm) {
        ProximityTone tone = {0};
        unsigned run = 0, pulses = 0;
        for (unsigned t = 0; t < 2500; t += 10) {
            if (proximity_level(&tone, mm, UINT32_MAX - 500u + t)) run += 10;
            else if (run) { assert(run == 70); run = 0; ++pulses; }
        }
        assert(pulses >= 2);
        assert(!proximity_level(&tone, 451, 2600));
    }
    EchoFilter e = {0};
    unsigned samples[] = {700,710,30,690,40,41};
    for (unsigned i=0;i<6;i++) {
        Reading r = filter_echo(&e,(Reading){samples[i],RANGE_NEAR,i}, 0);
        if (i>=1 && i<=3) assert(r.status == RANGE_CLEAR);
    }
    assert(e.output.status == RANGE_STOP);
    assert(filter_echo(&e,(Reading){65535,RANGE_FAULT,6}, 0).status==RANGE_STOP);
    assert(filter_echo(&e,(Reading){65535,RANGE_FAULT,6}, 0).status==RANGE_STOP);
    assert(filter_echo(&e,(Reading){65535,RANGE_FAULT,7}, 0).status==RANGE_FAULT && e.close_loss);
    assert(filter_echo(&e,(Reading){650,RANGE_CLEAR,8}, 0).status==RANGE_FAULT);
    assert(filter_echo(&e,(Reading){700,RANGE_CLEAR,9}, 0).status==RANGE_CLEAR && !e.close_loss);
    Reading missing = {UINT16_MAX, RANGE_FAULT, 10};
    assert(filter_echo(&e, missing, 0).status == RANGE_CLEAR);
    assert(filter_echo(&e,(Reading){680,RANGE_CLEAR,11}, 0).status == RANGE_CLEAR);
    missing.sequence = 12;
    assert(filter_echo(&e, missing, 0).status == RANGE_FAULT && !e.close_loss);
    assert(filter_echo(&e,(Reading){35,RANGE_STOP,13}, 0).status == RANGE_FAULT);
    missing.sequence = 14;
    assert(filter_echo(&e, missing, 0).status == RANGE_FAULT);
    assert(filter_echo(&e,(Reading){32,RANGE_STOP,15}, 0).status == RANGE_FAULT);
    assert(filter_echo(&e,(Reading){34,RANGE_STOP,16}, 0).status == RANGE_STOP);
    EchoFilter near = {0};
    for (unsigned i = 0; i < 12; ++i) {
        const unsigned mm[] = {40, 40, 60, 75, 60, 70, 75, 40, 40, 65535, 65535, 65535};
        filter_echo(&near, (Reading){mm[i], mm[i] == 65535 ? RANGE_FAULT : RANGE_STOP, i}, i * 100);
        assert(near.continuous == ((i >= 1 && i <= 5) || (i >= 8 && i <= 10)));
    }
    for (unsigned t = 0; t < 20000; ++t) {
        assert(!alarm_level(RANGE_FAULT,t));
        assert(alarm_level(CAN_OFFLINE,t) == (t < 70 || (t >= 200 && t < 270)));
    }
    puts("Teste trecute: senzor, protocol, secvență, revenire, buton și avertizare");
}
