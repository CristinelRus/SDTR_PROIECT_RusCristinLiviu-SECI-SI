#include "ultrasonic.h"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

#if NODE_SENSOR
static TaskHandle_t waiter;

void ultrasonic_init(void)
{
    __HAL_RCC_TIM1_CLK_ENABLE();
    uint32_t clock = HAL_RCC_GetPCLK2Freq();
    if (RCC->CFGR & RCC_CFGR_PPRE2_2) clock *= 2;
    TIM1->PSC = clock / 1000000u - 1u;
    TIM1->ARR = UINT16_MAX;
    /* CH2 captează intern semnalul TI1. */
    TIM1->CCMR1 = TIM_CCMR1_CC1S_0 | TIM_CCMR1_CC2S_1;
    TIM1->EGR = TIM_EGR_UG;
    TIM1->SR = 0;
    TIM1->CR1 = TIM_CR1_CEN;
    HAL_NVIC_SetPriority(TIM1_CC_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(TIM1_CC_IRQn);
}

void TIM1_CC_IRQHandler(void)
{
    TIM1->DIER = 0;
    TIM1->CCER = 0;
    uint32_t flags = TIM1->SR;
    uint16_t rise = TIM1->CCR1, fall = TIM1->CCR2;
    TIM1->SR = 0;
    uint32_t width = 0;
    if ((flags & (TIM_SR_CC1IF | TIM_SR_CC2IF | TIM_SR_CC1OF | TIM_SR_CC2OF)) ==
        (TIM_SR_CC1IF | TIM_SR_CC2IF) && fall > rise && fall <= 30000)
        width = fall - rise;
    BaseType_t wake = pdFALSE;
    xTaskNotifyFromISR(waiter, width, eSetValueWithOverwrite, &wake);
    portYIELD_FROM_ISR(wake);
}

Reading ultrasonic_measure(uint8_t sequence)
{
    uint32_t width = 0;
    taskENTER_CRITICAL();
    if (GPIOA->IDR & SONAR_ECHO_PIN) {
        taskEXIT_CRITICAL();
        return reading_from_pulse(0, sequence);
    }
    xTaskNotifyStateClear(NULL);
    waiter = xTaskGetCurrentTaskHandle();
    TIM1->CNT = 0;
    TIM1->SR = 0;
    TIM1->CCER = TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC2P;
    TIM1->DIER = TIM_DIER_CC2IE;
    GPIOA->BSRR = SONAR_TRIG_PIN;
    uint16_t start = TIM1->CNT;
    while ((uint16_t)(TIM1->CNT - start) < 12u) {}
    GPIOA->BRR = SONAR_TRIG_PIN;
    taskEXIT_CRITICAL();

    if (xTaskNotifyWait(0, UINT32_MAX, &width, pdMS_TO_TICKS(30)) != pdTRUE)
        width = 0;
    taskENTER_CRITICAL();
    TIM1->DIER = 0;
    TIM1->CCER = 0;
    TIM1->SR = 0;
    NVIC_ClearPendingIRQ(TIM1_CC_IRQn);
    taskEXIT_CRITICAL();
    return reading_from_pulse((uint16_t)width, sequence);
}
#endif
