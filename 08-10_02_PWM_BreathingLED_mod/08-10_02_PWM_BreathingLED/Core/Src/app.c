/**
 * @file    app.c
 * @brief   K1(PE0,下降沿 EXTI) 循环切换模式;L7(PF6,TIM10_CH1) 用 PWM 调光。
 *
 * 三部分分工,互不阻塞:
 *   EXTI0 中断    —— 只置"有按键候选"标志,不消抖、不做业务;
 *   TIM6 更新中断 —— 只把 1 ms 节拍加 1;
 *   主循环        —— 取走标志,连续采样确认按下/释放,再改模式并刷新 CCR1。
 * TIM10 由硬件持续输出 10 kHz PWM,不占用中断。
 */
#include "main.h"
#include "tim.h"
#include "app.h"
#include "app_config.h"

/* 中断与主循环共享的变量:Cortex-M4 上对齐的 32 位读是单次访问,
 * 但"读出并清零"不是原子操作,App_Process 用 PRIMASK 保护。 */
static volatile uint32_t app_tick_ms;   /* TIM6 中断累加的毫秒节拍 */
static volatile uint8_t key_candidate;  /* EXTI0 置位,主循环取走后清零 */

#if APP_FIXED_CCR < 0
/* 以下只在主循环里使用,可在调试器的 Watch 窗口直接观察。 */
static AppMode app_mode;                /* 当前模式 */
static uint32_t mode_started_ms;        /* 进入当前模式的时刻 */
static uint32_t sample_ms;              /* 上一次按键采样的时刻 */
static uint8_t key_tracking;            /* 1 = 正在跟踪一次完整的按下过程 */
static uint8_t press_confirmed;         /* 1 = 本次按下已生效,长按不重复切换 */
static uint8_t low_samples;             /* 连续低电平采样次数 */
static uint8_t high_samples;            /* 连续高电平采样次数 */

/* 切换模式,并给出该模式的起始 CCR:闪烁从"亮"开始,呼吸从 0 开始递增。 */
static void App_SetMode(AppMode mode, uint32_t now)
{
  app_mode = mode;
  mode_started_ms = now;
  __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1,
                        mode == APP_MODE_BREATHE ? 0U : APP_PWM_MAX);
}

/* 每 1 ms 采样一次按键:连续 APP_DEBOUNCE_MS 次电平一致才认为状态稳定。 */
static void App_SampleKey(uint32_t now)
{
  uint32_t gap = now - sample_ms;

  if (gap == 0U) return;              /* 同一毫秒内重复调用不重复计数 */
  sample_ms = now;
  if (gap != 1U) {
    /* 主循环被阻塞过,中间那段时间的输入没被观察到,只能丢弃计数重来。 */
    low_samples = 0U;
    high_samples = 0U;
  }
  if (key_tracking == 0U) return;     /* 还没收到按下事件,不跟踪电平 */

  if (HAL_GPIO_ReadPin(K1_GPIO_Port, K1_Pin) == GPIO_PIN_RESET) {
    high_samples = 0U;
    if (low_samples < APP_DEBOUNCE_MS) ++low_samples;
    if ((low_samples == APP_DEBOUNCE_MS) && (press_confirmed == 0U)) {
      press_confirmed = 1U;           /* 长按期间只切换一次 */
      App_SetMode((AppMode)((app_mode + 1U) % APP_MODE_COUNT), now);
    }
  } else {
    low_samples = 0U;
    if (high_samples < APP_DEBOUNCE_MS) ++high_samples;
    if (high_samples == APP_DEBOUNCE_MS) {
      /* 稳定松开:结束本次按键,等下一次 EXTI 事件重新武装。 */
      key_tracking = 0U;
      press_confirmed = 0U;
      high_samples = 0U;
    }
  }
}

/* 闪烁:每 APP_BLINK_INTERVAL_MS 翻转一次,亮、暗各占一半。 */
static uint32_t BlinkCcr(uint32_t elapsed)
{
  return ((elapsed / APP_BLINK_INTERVAL_MS) & 1U) ? 0U : APP_PWM_MAX;
}

/* 呼吸:一个周期共 2*APP_PWM_MAX/APP_BREATH_STEP 个时间片,
 * 前半段线性上升、后半段线性下降,最高点和最低点都不停留。
 * 同一时间片内重复调用得到相同的 CCR;若主循环卡顿,
 * 直接跳到按时间算出的位置,而不是补跑一串循环。 */
static uint32_t BreatheCcr(uint32_t elapsed)
{
  uint32_t phase = (elapsed / APP_BREATH_INTERVAL_MS) %
                   (2U * APP_PWM_MAX / APP_BREATH_STEP);

  if (phase <= APP_PWM_MAX / APP_BREATH_STEP)
    return phase * APP_BREATH_STEP;
  return 2U * APP_PWM_MAX - phase * APP_BREATH_STEP;
}
#endif /* APP_FIXED_CCR < 0 */

void App_Init(void)
{
  app_tick_ms = 0U;
  key_candidate = 0U;

#if APP_FIXED_CCR >= 0
  /* 固定 CCR 的测试固件:直接写死占空比,效果逻辑不参与编译。 */
  __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, APP_FIXED_CCR);
#else
  sample_ms = 0U;
  key_tracking = 0U;
  press_confirmed = 0U;
  low_samples = 0U;
  high_samples = 0U;
  App_SetMode(APP_MODE_ON, 0U);
#endif

  /* HAL 的 PWM_ConfigChannel 已经打开 OC1PE,这里把依赖写明:
   * 先用更新事件把初始 CCR 送进影子寄存器,再启动,避免首个周期占空比错误。 */
  __HAL_TIM_ENABLE_OCxPRELOAD(&htim10, TIM_CHANNEL_1);
  if (HAL_TIM_GenerateEvent(&htim10, TIM_EVENTSOURCE_UPDATE) != HAL_OK)
    Error_Handler();
  if (HAL_TIM_PWM_Start(&htim10, TIM_CHANNEL_1) != HAL_OK) Error_Handler();
  /* HAL 初始化时的 UG 可能留下 UIF,先清掉再打开 1 ms 中断。 */
  __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
  if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK) Error_Handler();
}

void App_Process(void)
{
  uint32_t now;
#if APP_FIXED_CCR < 0
  uint32_t elapsed, ccr;
#endif
  uint8_t candidate;
  uint32_t primask = __get_PRIMASK();

  /* 读出并清零候选标志必须原子:先关中断,结束后恢复原来的 PRIMASK,
   * 不能无条件开中断,否则会破坏调用者的临界区。 */
  __disable_irq();
  now = app_tick_ms;
  candidate = key_candidate;
  key_candidate = 0U;
  __set_PRIMASK(primask);

#if APP_FIXED_CCR >= 0
  /* 测试固件不跑效果逻辑,以免覆盖已设定的 CCR。 */
  (void)now;
  (void)candidate;
  return;
#else
  if (candidate != 0U) key_tracking = 1U;   /* 检测到下降沿,开始跟踪本次按键 */
  App_SampleKey(now);

  elapsed = now - mode_started_ms;          /* 无符号相减,32 位回绕也正确 */
  if (app_mode == APP_MODE_ON) {
    ccr = APP_PWM_MAX;
  } else if (app_mode == APP_MODE_BLINK) {
    ccr = BlinkCcr(elapsed);
  } else {
    ccr = BreatheCcr(elapsed);
  }
  __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, ccr);
#endif
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == K1_Pin) key_candidate = 1U;
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6) ++app_tick_ms;
}
