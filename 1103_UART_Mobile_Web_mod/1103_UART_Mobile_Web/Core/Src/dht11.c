/**
 * @file    dht11.c
 * @brief   DHT11 单总线驱动(PC13),全程非阻塞:中断里只记时间戳,
 *          主循环按状态机推进,不做忙等、不在中断里收发串口。
 *
 * 一次采样分三步:
 *   1. 主机拉低总线 >18 ms 作为起始信号,然后释放;
 *   2. 改为双边沿中断,记录 41 个高电平脉宽(1 个响应 + 40 个数据位);
 *   3. 按时长判定 0/1(约 26 us 为 0,约 70 us 为 1),拼字节并校验。
 */
#include "main.h"
#include "dht11.h"

#define DHT11_PIN            GPIO_PIN_13
#define DHT11_PULSE_COUNT    41    /* 1 个响应脉冲 + 40 个数据位 */
#define DHT11_BIT_COUNT      40
#define DHT11_PERIOD_MS      2100U /* 两次采样间隔,DHT11 要求 >= 2 s */
#define DHT11_START_LOW_MS   20U   /* 起始低电平保持时间(要求 >= 18 ms) */
#define DHT11_CAPTURE_MS     10U   /* 采完 41 个脉冲的超时时间 */
#define CYCLES_PER_US        (SystemCoreClock / 1000000U)

/* 主循环状态机所处阶段。 */
enum {
    PHASE_IDLE = 0,     /* 等采样周期到 */
    PHASE_START_LOW,    /* 总线已拉低,等起始信号保持够时间 */
    PHASE_CAPTURE       /* 已放开总线,正在等/收数据脉冲 */
};

DhtState dht11;

static volatile uint32_t edge_tick;                     /* 上升沿的 DWT 计数值 */
static volatile uint16_t pulse_width_us[DHT11_PULSE_COUNT]; /* 每个高电平的宽度(us) */
static volatile uint8_t pulse_count;                    /* 已记录的脉冲个数 */
static uint32_t phase_deadline;                         /* 当前阶段的超时时刻 */
static uint8_t phase;

/* 释放总线:拉高后切成无上下拉的输入,由 DHT11 自己驱动。 */
static void release_bus(void)
{
    GPIO_InitTypeDef gpio = {0};

    HAL_GPIO_WritePin(GPIOC, DHT11_PIN, GPIO_PIN_SET);
    gpio.Pin = DHT11_PIN;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOC, &gpio);
}

void DHT11_Init(void)
{
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    /* 用 DWT 周期计数器量脉宽,精度到 us,比 HAL_GetTick 的 1 ms 细得多。 */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    release_bus();
    HAL_NVIC_SetPriority(EXTI15_10_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
    phase_deadline = HAL_GetTick() + DHT11_PERIOD_MS;
}

/* 双边沿回调:上升沿记起点,下降沿算高电平宽度。 */
void DHT11_EdgeIRQ(void)
{
    uint32_t cycle = DWT->CYCCNT;

    if (phase != PHASE_CAPTURE) return;

    if (GPIOC->IDR & DHT11_PIN) {
        edge_tick = cycle;
    } else if (edge_tick && pulse_count < DHT11_PULSE_COUNT) {
        pulse_width_us[pulse_count++] = (uint16_t)((cycle - edge_tick) / CYCLES_PER_US);
        edge_tick = 0;
    }
}

void EXTI15_10_IRQHandler(void)
{
    if (EXTI->PR & DHT11_PIN) {
        EXTI->PR = DHT11_PIN;   /* 写 1 清挂起位 */
        DHT11_EdgeIRQ();
    }
}

void DHT11_Task(void)
{
    uint32_t now = HAL_GetTick();
    GPIO_InitTypeDef gpio = {0};

    /* 没到时间且没提前收满脉冲,就什么都不做。 */
    if ((int32_t)(now - phase_deadline) < 0 &&
        !(phase == PHASE_CAPTURE && pulse_count >= DHT11_PULSE_COUNT)) return;

    if (phase == PHASE_IDLE) {
        /* 第一步:关边沿中断,把总线拉低作为起始信号。 */
        EXTI->IMR &= ~DHT11_PIN;
        HAL_GPIO_WritePin(GPIOC, DHT11_PIN, GPIO_PIN_RESET);
        gpio.Pin = DHT11_PIN;
        gpio.Mode = GPIO_MODE_OUTPUT_OD;
        gpio.Pull = GPIO_NOPULL;
        gpio.Speed = GPIO_SPEED_FREQ_LOW;
        HAL_GPIO_Init(GPIOC, &gpio);
        phase = PHASE_START_LOW;
        phase_deadline = now + DHT11_START_LOW_MS;
    } else if (phase == PHASE_START_LOW) {
        /* 第二步:放开总线并打开双边沿中断,开始收脉冲。 */
        pulse_count = 0;
        edge_tick = 0;
        phase = PHASE_CAPTURE;
        gpio.Pin = DHT11_PIN;
        gpio.Mode = GPIO_MODE_IT_RISING_FALLING;
        gpio.Pull = GPIO_NOPULL;
        HAL_GPIO_Init(GPIOC, &gpio);
        EXTI->PR = DHT11_PIN;
        phase_deadline = now + DHT11_CAPTURE_MS;
    } else {
        /* 第三步:解析。先判脉冲个数,再判宽度,最后异或校验。 */
        uint8_t raw[5] = {0};
        uint8_t status = (pulse_count == DHT11_PULSE_COUNT) ? 0U : 1U;

        EXTI->IMR &= ~DHT11_PIN;
        if (!status) {
            /* 响应脉冲约 80 us,超出 55..110 us 就不是 DHT11。 */
            if (pulse_width_us[0] < 55U || pulse_width_us[0] > 110U) status = 2U;
            for (int i = 0; i < DHT11_BIT_COUNT; ++i) {
                uint16_t width = pulse_width_us[i + 1U];

                if (width < 10U || width > 100U) status = 2U;
                raw[i / 8] = (uint8_t)((raw[i / 8] << 1) | (width > 50U));
            }
            if ((uint8_t)(raw[0] + raw[1] + raw[2] + raw[3]) != raw[4]) status = 3U;
        }
#ifdef DHT11_FORCE_ERROR
        status = 1U;   /* 只用于单独编的故障测试固件 */
#endif
        dht11.status = status;
        if (!status) {
            /* raw[0]/raw[2] 是整数部分,raw[1]/raw[3] 是小数部分,统一放大 10 倍。 */
            dht11.humidity = (uint16_t)(raw[0] * 10U + raw[1]);
            int16_t temperature = (int16_t)(raw[2] * 10U + (raw[3] & 0x7f));
            dht11.temperature = (raw[3] & 0x80) ? (int16_t)-temperature : temperature;
            dht11.valid = 1;
            dht11.successes++;
        } else {
            dht11.failures++;
        }
        dht11.completed++;
        release_bus();
        phase = PHASE_IDLE;
        phase_deadline = now + DHT11_PERIOD_MS;
    }
}
