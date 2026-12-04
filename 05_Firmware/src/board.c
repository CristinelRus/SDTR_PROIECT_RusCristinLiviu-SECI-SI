#include "board.h"
#include "protocol.h"
#include "FreeRTOS.h"
#include "task.h"

volatile uint32_t board_fault;

static void configure(GPIO_TypeDef *port, uint32_t pins, uint32_t mode, uint32_t pull)
{
    GPIO_InitTypeDef config = {0};
    config.Pin = pins;
    config.Mode = mode;
    config.Pull = pull;
    config.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(port, &config);
}
void board_status(bool on)
{
    HAL_GPIO_WritePin(GPIOC, STATUS_LED_PIN, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
}
void board_panic(uint32_t code)
{
    __disable_irq();
    board_fault = code;
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
#if !NODE_SENSOR && BUZZER_ENABLED
    board_alarm(false);
    configure(GPIOB, BUZZER_PIN, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL);
#endif
    configure(GPIOC, STATUS_LED_PIN, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL);
    for (;;) {
        for (uint32_t i = 0; i < code; ++i) {
            board_status(true);
            for (volatile uint32_t t = 0; t < 180000; ++t) __NOP();
            board_status(false);
            for (volatile uint32_t t = 0; t < 180000; ++t) __NOP();
        }
        for (volatile uint32_t t = 0; t < 1600000; ++t) __NOP();
    }
}
static void configure_clock(void)
{
    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLMUL = RCC_PLL_MUL9;
    osc.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
    /* Cer cristalul de 8 MHz pentru a mentine temporizarea CAN intre cele doua placi. */
    if (HAL_RCC_OscConfig(&osc) != HAL_OK)
        board_panic(FAULT_CLOCK);
    RCC_ClkInitTypeDef clk = {0};
    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV2;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2) != HAL_OK)
        board_panic(FAULT_CLOCK);
    if (HAL_RCC_GetPCLK1Freq() != 36000000u || SystemCoreClock != 72000000u)
        board_panic(FAULT_CLOCK);
}
void board_init(void)
{
#ifdef APP_VECTOR
    SCB->VTOR = APP_VECTOR;
#else
    SCB->VTOR = FLASH_BASE;
#endif
    __DSB();
    __ISB();
    __HAL_RCC_USB_CLK_ENABLE();
    __HAL_RCC_USB_FORCE_RESET();
    __HAL_RCC_USB_RELEASE_RESET();
    __HAL_RCC_USB_CLK_DISABLE();
    HAL_Init();
    configure_clock();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    __HAL_RCC_AFIO_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
    GPIOC->BSRR = STATUS_LED_PIN;
    configure(GPIOC, STATUS_LED_PIN, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL);
#if NODE_SENSOR
    GPIOA->BRR = SONAR_TRIG_PIN;
    configure(GPIOA, SONAR_TRIG_PIN, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL);
    configure(GPIOA, SONAR_ECHO_PIN, GPIO_MODE_INPUT, GPIO_NOPULL);
#else
    configure(GPIOB, GPIO_PIN_12, GPIO_MODE_INPUT, GPIO_PULLUP);
#if BUZZER_ENABLED
    board_alarm(false);
    configure(GPIOB, BUZZER_PIN, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL);
#endif
#endif
}
void board_alarm(bool on)
{
#if !NODE_SENSOR && BUZZER_ENABLED
    HAL_GPIO_WritePin(GPIOB, BUZZER_PIN, on == BUZZER_ACTIVE_HIGH ? GPIO_PIN_SET : GPIO_PIN_RESET);
#else
    (void)on;
#endif
}
void xPortSysTickHandler(void);
void SysTick_Handler(void)
{
    HAL_IncTick();
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
        xPortSysTickHandler();
}
void vApplicationMallocFailedHook(void) { board_panic(FAULT_MEMORY); }
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    board_panic(FAULT_STACK);
}
void HardFault_Handler(void) { board_panic(FAULT_ASSERT); }

static uint32_t previous_cycles;
static uint64_t total_cycles;
void runtime_init(void)
{
    previous_cycles = DWT->CYCCNT;
    total_cycles = 0;
}
uint64_t runtime_ticks(void)
{
    /* Protejez actualizarea acumulatorului pe 64 de biți. */
    uint32_t mask = __get_PRIMASK();
    __disable_irq();
    uint32_t now = DWT->CYCCNT;
    total_cycles += (uint32_t)(now - previous_cycles);
    previous_cycles = now;
    uint64_t ticks = total_cycles >> 6;
    __set_PRIMASK(mask);
    return ticks;
}
