/**
 * @file    app.c
 * @brief   1103_UART_Mobile_Web 应用层:串口校时、数码管走时、LCD 显示与 DHT11 采集。
 *
 * 硬件分工:
 *   USART1  PA9/PA10,115200-8-N-1   与手机网页 / 上位机通信
 *   TIM6    1 s 更新中断            软件时钟的秒计数
 *   TIM7    1 ms 更新中断           六位数码管动态扫描
 *   FSMC NE4 (0x6C000000)           LCD 命令 / 数据
 *   FSMC NE3 (0x68000000)           数码管段码 + 位选锁存
 *   PE0..PE2                        三个校时按键(低有效)
 *   PC13                            DHT11 单总线
 *
 * 串口协议(每帧 7 字节,收到的每个字节都回一条 "ACK,<序号>"):
 *   [0] 年 0..99   [1] 月   [2] 日   [3] 星期 1..7   [4] 时   [5] 分   [6] 秒
 *   校验通过回 "TIME,OK,YY-MM-DD HH:MM:SS",否则回 "TIME,ERR,INVALID_DATE"。
 *   DHT11 每完成一次采样上报 "ENV,<时间>,<温度 x10>,<湿度 x10>,0"。
 */
#include "app.h"
#include "dht11.h"
#include <stdio.h>
#include <string.h>

/* 串口环形缓冲:容量取 2 的幂,用掩码代替取模。 */
#define RX_BUFFER_SIZE 128U
#define RX_INDEX_MASK (RX_BUFFER_SIZE - 1U)

#define CLOCK_FRAME_SIZE   7     /* 一帧校时数据的字节数 */
#define KEY_COUNT          3     /* PE0/PE1/PE2 三个校时键 */
#define KEY_DEBOUNCE_MS    30U   /* 电平稳定这么久才算一次有效按下 */
#define UART_TX_TIMEOUT_MS 30U   /* 发送阻塞超过这个时间就丢弃本条消息 */
#define DIGIT_COUNT        6     /* 六位数码管 */

/* 六个位码端口地址:段码在低字节,位选在高字节。 */
#define SEVEN_SEG_PORT ((volatile uint16_t *)0x68000000)

/* clock_fields[] 各下标含义,顺序与串口帧一致。 */
enum {
    FIELD_YEAR = 0,
    FIELD_MONTH,
    FIELD_DAY,
    FIELD_WEEKDAY,   /* 1 = 星期一 */
    FIELD_HOUR,
    FIELD_MINUTE,
    FIELD_SECOND,
    FIELD_COUNT
};

/* 现在的日期时间;初值 2026-12-02 星期三 08:00:00。 */
static volatile uint8_t clock_fields[FIELD_COUNT] = {26, 12, 2, 3, 8, 0, 0};

/* 串口接收环形缓冲:中断写 head,主循环读 tail。 */
static volatile uint8_t rx_queue[RX_BUFFER_SIZE];
static volatile uint8_t rx_head, rx_tail;

/* 串口统计量,可在调试器里观察通信质量。 */
volatile uint32_t uart_bytes, uart_errors, uart_overflows, uart_frames;

static uint8_t packet[CLOCK_FRAME_SIZE];   /* 正在拼的校时帧 */
static uint8_t packet_pos;                 /* 已收到的字节数 */
static uint8_t ack_sequence;               /* ACK 序号,收一字节加一 */

static uint32_t shown_sample;                       /* 已显示过的采样序号 */
static uint32_t shown_second = 0xffffffffU;         /* 已显示的秒,初值保证首帧必刷 */

static const char *const week_names[] = {
    "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"
};

/* 数码管段码表:共阳,位为 0 时该段点亮,下标即数字 0..9。 */
static const uint8_t seven_seg_code[10] = {
    0xc0, 0xf9, 0xa4, 0xb0, 0x99, 0x92, 0x82, 0xf8, 0x80, 0x90
};

/*---------------------------------------------------------------------------*/
/* 串口                                                                       */
/*---------------------------------------------------------------------------*/

/* 阻塞发送,但带超时:串口没接或对端不接收时不会把主循环卡死。 */
static void uart_send_text(const char *text)
{
    uint32_t begin = HAL_GetTick();

    for (; *text; text++) {
        while (!(USART1->SR & USART_SR_TXE)) {
            if (HAL_GetTick() - begin > UART_TX_TIMEOUT_MS) return;
        }
        USART1->DR = (uint8_t)*text;
    }
}

/* 把当前时间格式化成 "YY-MM-DD HH:MM:SS"。
 * 读取期间关掉 TIM6 中断,避免拼出半新半旧的日期。 */
static void format_datetime(char *out)
{
    uint8_t snapshot[FIELD_COUNT];

    NVIC_DisableIRQ(TIM6_DAC_IRQn);
    for (int i = 0; i < FIELD_COUNT; i++) snapshot[i] = clock_fields[i];
    NVIC_EnableIRQ(TIM6_DAC_IRQn);

    sprintf(out, "%02u-%02u-%02u %02u:%02u:%02u",
            (unsigned)snapshot[FIELD_YEAR], (unsigned)snapshot[FIELD_MONTH],
            (unsigned)snapshot[FIELD_DAY], (unsigned)snapshot[FIELD_HOUR],
            (unsigned)snapshot[FIELD_MINUTE], (unsigned)snapshot[FIELD_SECOND]);
}

/* 中断里把一个字节放进环形缓冲;满了只计溢出,不阻塞。 */
static void rx_push(uint8_t byte)
{
    uint8_t next = (uint8_t)((rx_head + 1U) & RX_INDEX_MASK);

    uart_bytes++;
    if (next != rx_tail) {
        rx_queue[rx_head] = byte;
        __DMB();            /* 先写好数据,再更新 head 给主循环看 */
        rx_head = next;
    } else {
        uart_overflows++;
    }
}

void USART1_IRQHandler(void)
{
    uint32_t status = USART1->SR;

    if (status & (USART_SR_RXNE | USART_SR_ORE | USART_SR_FE | USART_SR_NE)) {
        uint8_t byte = (uint8_t)USART1->DR;   /* 读 DR 同时清掉上述标志 */

        if (status & (USART_SR_ORE | USART_SR_FE | USART_SR_NE)) uart_errors++;
        if (status & USART_SR_RXNE) rx_push(byte);
    }
}

/*---------------------------------------------------------------------------*/
/* 定时器中断                                                                 */
/*---------------------------------------------------------------------------*/

/* 秒计数:秒进 60 归零并进位到分,分进 60 进位到时,时进 24 归零。 */
static void rtc_tick(void)
{
    if (++clock_fields[FIELD_SECOND] == 60) {
        clock_fields[FIELD_SECOND] = 0;
        if (++clock_fields[FIELD_MINUTE] == 60) {
            clock_fields[FIELD_MINUTE] = 0;
            if (++clock_fields[FIELD_HOUR] == 24) clock_fields[FIELD_HOUR] = 0;
        }
    }
}

void TIM6_DAC_IRQHandler(void)
{
    if (TIM6->SR & TIM_SR_UIF) {
        TIM6->SR = 0;
        rtc_tick();
    }
}

/* 1 ms 扫一位:偶数位送十位数字,奇数位送个位数字,
 * 位选高字节只有一位为 0,其余为 1,这样 6 位轮流点亮看不出闪烁。 */
static void seven_seg_scan(void)
{
    static uint8_t digit;      /* 当前扫描到第几位,0..5 */

    uint8_t value = clock_fields[FIELD_HOUR + digit / 2];
    value = (digit & 1U) ? (uint8_t)(value % 10U) : (uint8_t)(value / 10U);
    *SEVEN_SEG_PORT = (uint16_t)(((uint16_t)(0xffU ^ (1U << digit)) << 8) | seven_seg_code[value]);
    digit = (uint8_t)((digit + 1U) % DIGIT_COUNT);
}

void TIM7_IRQHandler(void)
{
    if (TIM7->SR & TIM_SR_UIF) {
        TIM7->SR = 0;
        seven_seg_scan();
    }
}

/*---------------------------------------------------------------------------*/
/* 硬件初始化                                                                 */
/*---------------------------------------------------------------------------*/

/* USART1:PA9=TX、PA10=RX,复用 AF7,115200-8-N-1,打开接收中断。 */
static void uart1_hardware_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    gpio.Pin = GPIO_PIN_9 | GPIO_PIN_10;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* BRR 直接算:整数部分 + 0.5 的补偿,得到最接近的波特率分频。 */
    USART1->BRR = (HAL_RCC_GetPCLK2Freq() + 57600) / 115200;
    USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;
    HAL_NVIC_SetPriority(USART1_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
}

/* PE0..PE2:三个校时键,内部上拉,按下读到 0。 */
static void keys_hardware_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOE, &gpio);
}

/* FSMC:NE3 由 CubeMX 配好并接数码管锁存;NE4 接 LCD,
 * 这里把 NE3 的控制/时序寄存器整组复制给 NE4,
 * 让同一组数据总线上的两次访问时序保持一致(否则 NE4 不可写)。 */
static void fsmc_ne4_hardware_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    gpio.Pin = GPIO_PIN_12;         /* PG12 = NE4 片选 */
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF12_FSMC;
    HAL_GPIO_Init(GPIOG, &gpio);

    FSMC_Bank1->BTCR[6] = FSMC_Bank1->BTCR[4];
    FSMC_Bank1->BTCR[7] = FSMC_Bank1->BTCR[5];
    FSMC_Bank1E->BWTR[6] = FSMC_Bank1E->BWTR[4];
}

/* TIM6 = 1 s 秒脉冲;TIM7 = 1 ms 数码管扫描。
 * 定时器时钟 84 MHz:8400 x 10000 = 1 s,84 x 1000 = 1 ms。 */
static void timer_hardware_init(void)
{
    TIM6->PSC = 8399;
    TIM6->ARR = 9999;
    TIM6->EGR = TIM_EGR_UG;   /* 立即把 PSC 装进计数器 */
    TIM6->SR = 0;
    TIM6->DIER = TIM_DIER_UIE;
    HAL_NVIC_SetPriority(TIM6_DAC_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);

    TIM7->PSC = 83;
    TIM7->ARR = 999;
    TIM7->EGR = TIM_EGR_UG;
    TIM7->SR = 0;
    TIM7->DIER = TIM_DIER_UIE;
    HAL_NVIC_SetPriority(TIM7_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(TIM7_IRQn);

    TIM6->CR1 = TIM_CR1_CEN;
    TIM7->CR1 = TIM_CR1_CEN;
}

static void hardware_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_TIM6_CLK_ENABLE();
    __HAL_RCC_TIM7_CLK_ENABLE();

    uart1_hardware_init();
    keys_hardware_init();
    fsmc_ne4_hardware_init();
    timer_hardware_init();
}

/*---------------------------------------------------------------------------*/
/* 应用层任务                                                                 */
/*---------------------------------------------------------------------------*/

void App_Init(void)
{
    hardware_init();
    Display_Init();
    DHT11_Init();

    Display_Text(12, 24, "USART Clock + DHT11 Monitor", 1, LCD_BLUE, LCD_WHITE);
    Display_Fill(0, 120, 320, 120, LCD_BLUE);
    uart_send_text("BOOT,1103_UART_Mobile_Web,168MHz\r\n");
}

/* 串口收字节 -> 回 ACK -> 满 7 字节校验 -> 生效并回执。 */
static void uart_receive_task(void)
{
    char text[96];
    char date[32];

    if (rx_tail == rx_head) return;                 /* 没有新字节 */

    packet[packet_pos++] = rx_queue[rx_tail];
    rx_tail = (uint8_t)((rx_tail + 1U) & RX_INDEX_MASK);

    /* 每收一个字节就回一次,网页端靠它确认链路是通的。 */
    sprintf(text, "ACK,%u\r\n", (unsigned)ack_sequence++);
    uart_send_text(text);

    if (packet_pos < CLOCK_FRAME_SIZE) return;      /* 一帧还没收完 */

    packet_pos = 0;
    uart_frames++;

    if (Clock_Valid(packet)) {
        /* 写时钟要整体生效:关中断,改完清零秒计数器,再开中断。 */
        NVIC_DisableIRQ(TIM6_DAC_IRQn);
        for (int i = 0; i < FIELD_COUNT; i++) clock_fields[i] = packet[i];
        TIM6->CNT = 0;
        TIM6->SR = 0;
        NVIC_EnableIRQ(TIM6_DAC_IRQn);

        format_datetime(date);
        sprintf(text, "TIME,OK,%s\r\n", date);
    } else {
        sprintf(text, "TIME,ERR,INVALID_DATE\r\n");
    }
    uart_send_text(text);
}

/* 三个按键各管一个字段:PE0=时,PE1=分,PE2=秒,按下加一并回绕。 */
static void keys_task(void)
{
    static uint8_t previous[KEY_COUNT] = {1, 1, 1};   /* 上次读到的电平 */
    static uint8_t stable[KEY_COUNT] = {1, 1, 1};     /* 已确认的电平 */
    static uint32_t changed[KEY_COUNT];               /* 电平最后一次变化的时刻 */
    uint32_t now = HAL_GetTick();

    for (int i = 0; i < KEY_COUNT; i++) {
        uint8_t value = (uint8_t)((GPIOE->IDR >> i) & 1U);

        if (value != previous[i]) {
            previous[i] = value;
            changed[i] = now;                         /* 抖动了,重新计时 */
        }
        if (value != stable[i] && now - changed[i] >= KEY_DEBOUNCE_MS) {
            stable[i] = value;
            if (!value) {                             /* 只在按下沿动作 */
                NVIC_DisableIRQ(TIM6_DAC_IRQn);
                clock_fields[FIELD_HOUR + i] =
                    (uint8_t)((clock_fields[FIELD_HOUR + i] + 1U) % (i == 0 ? 24U : 60U));
                NVIC_EnableIRQ(TIM6_DAC_IRQn);
            }
        }
    }
}

/* 秒变化时刷新时间与日期,没变化不重复刷屏(避免 LCD 忙等)。 */
static void update_clock_display(void)
{
    char text[32];
    uint32_t second = clock_fields[FIELD_HOUR] * 3600U +
                      clock_fields[FIELD_MINUTE] * 60U +
                      clock_fields[FIELD_SECOND];

    if (second == shown_second) return;
    shown_second = second;

    sprintf(text, "%02u:%02u:%02u",
            (unsigned)clock_fields[FIELD_HOUR], (unsigned)clock_fields[FIELD_MINUTE],
            (unsigned)clock_fields[FIELD_SECOND]);
    Display_Text(80, 64, text, 2, LCD_RED, LCD_GREEN);

    sprintf(text, "20%02u-%02u-%02u %s",
            (unsigned)clock_fields[FIELD_YEAR], (unsigned)clock_fields[FIELD_MONTH],
            (unsigned)clock_fields[FIELD_DAY],
            week_names[clock_fields[FIELD_WEEKDAY] - 1]);
    Display_Fill(0, 100, 320, 16, LCD_WHITE);
    Display_Text((320 - (int)strlen(text) * 8) / 2, 100, text, 1, LCD_BLUE, LCD_WHITE);
}

/* DHT11 每采完一次:先串口上报,再更新温湿度显示与状态行。 */
static void update_environment_display(void)
{
    char text[96];
    char date[32];

    if (dht11.completed == shown_sample) return;
    shown_sample = dht11.completed;

    if (!dht11.status) {
        format_datetime(date);
        sprintf(text, "ENV,%s,%d,%u,0\r\n", date, dht11.temperature, (unsigned)dht11.humidity);
        uart_send_text(text);
    } else {
        sprintf(text, "ERR,DHT11,%u\r\n", (unsigned)dht11.status);
        uart_send_text(text);
    }

    if (dht11.valid) {
        int temperature = dht11.temperature;
        int magnitude = temperature < 0 ? -temperature : temperature;

        sprintf(text, "Temp: %s%d.%d C  ", temperature < 0 ? "-" : "",
                magnitude / 10, magnitude % 10);
        Display_Text(16, 128, text, 2, LCD_WHITE, LCD_BLUE);

        sprintf(text, "Humi: %u.%u %%RH ",
                (unsigned)(dht11.humidity / 10U), (unsigned)(dht11.humidity % 10U));
        Display_Text(16, 168, text, 2, LCD_WHITE, LCD_BLUE);
    } else {
        Display_Text(16, 128, "Temp: --.- C", 2, LCD_WHITE, LCD_BLUE);
        Display_Text(16, 168, "Humi: --.- %RH", 2, LCD_WHITE, LCD_BLUE);
    }

    Display_Fill(0, 214, 320, 20, LCD_BLUE);
    sprintf(text, "DHT11: %s%s", dht11.status ? "ERROR" : "OK",
            (dht11.status && dht11.valid) ? " (LAST DATA)" : "");
    Display_Text(16, 216, text, 1, LCD_WHITE, LCD_BLUE);
}

void App_Task(void)
{
    uart_receive_task();
    keys_task();
    DHT11_Task();
    update_clock_display();
    update_environment_display();
}
