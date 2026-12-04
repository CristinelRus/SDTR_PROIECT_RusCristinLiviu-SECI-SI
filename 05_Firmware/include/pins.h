#pragma once
#include "stm32f1xx_hal.h"
#define SONAR_ECHO_PIN GPIO_PIN_8
#define SONAR_TRIG_PIN GPIO_PIN_1
#define BUZZER_PIN GPIO_PIN_5
#define CAN_RX_PIN GPIO_PIN_8
#define CAN_TX_PIN GPIO_PIN_9
#define STATUS_LED_PIN GPIO_PIN_13

#ifndef BUZZER_ACTIVE_HIGH
#define BUZZER_ACTIVE_HIGH 1
#endif
#ifndef BUZZER_ENABLED
#define BUZZER_ENABLED 1
#endif
