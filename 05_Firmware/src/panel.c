#if !NODE_SENSOR
#include "panel.h"
#include "stm32f1xx_hal.h"
#include <string.h>
#include "board.h"

static I2C_HandleTypeDef bus;
static uint16_t address;
static volatile uint8_t last_display;

uint8_t panel_last_address(void)
{
    return last_display;
}
static bool send(uint8_t type, uint8_t *data, uint16_t length)
{
    return HAL_I2C_Mem_Write(&bus, address, type, I2C_MEMADD_SIZE_8BIT, data, length, 22) == HAL_OK;
}

static void wait_5us(void)
{
    /* La 72 MHz, 360 NOP garanteaza cel putin 5 us. */
    for (unsigned i = 0; i < 360u; ++i) __NOP();
}

static bool clear_i2c_lines(GPIO_InitTypeDef io)
{
    const uint16_t scl = GPIO_PIN_6, sda = GPIO_PIN_7;
    GPIOB->BSRR = scl | sda;
    io.Mode = GPIO_MODE_OUTPUT_OD;
    HAL_GPIO_Init(GPIOB, &io);
    wait_5us();
    for (unsigned i = 0; i < 9 && !(GPIOB->IDR & sda); ++i) {
        GPIOB->BRR = scl;
        wait_5us();
        GPIOB->BSRR = scl;
        wait_5us();
        if (!(GPIOB->IDR & scl)) return false;
    }
    GPIOB->BRR = scl | sda;
    wait_5us();
    GPIOB->BSRR = scl;
    wait_5us();
    GPIOB->BSRR = sda;
    wait_5us();
    return (GPIOB->IDR & (scl | sda)) == (scl | sda);
}

static bool configure_display(void)
{
    uint8_t config[] = {0xd5,0x80,0xa8,63,0xd3,0,0x40,0x8d,0x14,0x20,2,
                            0xa0,0xc0,0xda,0x12,0x81,0x7f,0xd9,0xf1,0xdb,0x40,0xa4,0xa6,0xaf};
    return send(0, config, sizeof config);
}

static bool probe(void)
{
    GPIO_InitTypeDef io = {
        .Pin = GPIO_PIN_6 | GPIO_PIN_7, .Mode = GPIO_MODE_AF_OD, .Speed = GPIO_SPEED_FREQ_HIGH
    };
    __HAL_RCC_I2C1_CLK_ENABLE();
    __HAL_RCC_I2C1_FORCE_RESET();
    __HAL_RCC_I2C1_RELEASE_RESET();
    if (!clear_i2c_lines(io)) { GPIOB->BSRR = io.Pin; return false; }
    HAL_GPIO_Init(GPIOB, &io);
    memset(&bus, 0, sizeof bus);
    bus.Instance = I2C1;
    bus.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    bus.Init.ClockSpeed = 100000;
    bus.Init.DutyCycle = I2C_DUTYCYCLE_2;
    if (HAL_I2C_Init(&bus) != HAL_OK) return false;
    for (uint16_t a = 0x3c; a <= 0x3d; ++a) {
        if (HAL_I2C_IsDeviceReady(&bus, a << 1, 1, 8) != HAL_OK) continue;
        address = a << 1;
        if (configure_display()) return true;
        address = 0;
    }
    return false;
}

bool panel_pressed(void)
{
    return !(GPIOB->IDR & GPIO_PIN_12);
}

bool panel_draw(const PanelView *view)
{
    static uint32_t last_probe;
    static bool attempted;
    static uint8_t previous[8][128];
    static uint8_t valid;
    static uint32_t last_refresh;
    uint32_t now = HAL_GetTick();
    if (!address) {
        if (attempted && now - last_probe < 1000u) return false;
        attempted = true;
        last_probe = now;
        valid = 0;
        if (!probe()) return false;
        last_refresh = now;
    } else if (now - last_refresh >= 3000u) {
        /* Refac imaginea si dupa un reset scurt al alimentarii OLED. */
        if (!configure_display()) {
            last_display = 0;
            address = 0;
            last_probe = now;
            return false;
        }
        valid = 0;
        last_refresh = now;
    }
    for (unsigned page = 0; page < 8; ++page) {
        uint8_t pixels[128];
        panel_pixels(view, page, pixels);
        if ((valid & (1u << page)) && memcmp(pixels, previous[page], sizeof pixels) == 0) continue;
        uint8_t pos[] = {0xb0 + page,0,0x10};
        if (!send(0, pos, sizeof pos) || !send(0x40, pixels, sizeof pixels)) {
            last_display = 0;
            address = 0;
            last_probe = HAL_GetTick();
            return false;
        }
        memcpy(previous[page], pixels, sizeof pixels);
        valid |= 1u << page;
    }
    last_display = address >> 1;
    return true;
}
#endif
