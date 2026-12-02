/* K1/PE0 candidate capture + foreground debounce, L7/PF6 TIM10 PWM. */
#include "main.h"
#include "tim.h"
#include "app.h"
#include "app_config.h"

/* ISR-shared: aligned 32-bit tick reads are single accesses on Cortex-M4.
 * volatile does not make read-and-clear atomic; App_Process uses PRIMASK. */
static volatile uint32_t app_tick_ms;
static volatile uint8_t key_candidate;

/* Foreground-only state; useful in the debugger's Watch window. */
static AppMode app_mode;
static uint32_t mode_started_ms;
static uint32_t sample_ms;
static uint8_t key_tracking, press_confirmed;
static uint8_t low_samples, high_samples;

static void SetMode(AppMode mode, uint32_t now)
{
  app_mode = mode;
  mode_started_ms = now;
  /* Blink starts on; breathing starts at zero, increasing. */
  __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1,
                       mode == APP_MODE_BREATHE ? 0U : APP_PWM_MAX);
}

static void SampleKey(uint32_t now)
{
  uint32_t gap = now - sample_ms;
  if (gap == 0U) return;            /* Never count repeated loop iterations. */
  sample_ms = now;
  if (gap != 1U) {
    /* A stalled main loop cannot reconstruct unobserved input samples. */
    low_samples = 0U;
    high_samples = 0U;
  }
  if (key_tracking == 0U) return;

  if (HAL_GPIO_ReadPin(K1_GPIO_Port, K1_Pin) == GPIO_PIN_RESET) {
    high_samples = 0U;
    if (low_samples < APP_DEBOUNCE_MS) ++low_samples;
    if ((low_samples == APP_DEBOUNCE_MS) && (press_confirmed == 0U)) {
      press_confirmed = 1U;
      SetMode((AppMode)(((unsigned)app_mode + 1U) % 3U), now);
    }
  } else {
    low_samples = 0U;
    if (high_samples < APP_DEBOUNCE_MS) ++high_samples;
    if (high_samples == APP_DEBOUNCE_MS) {
      key_tracking = 0U;
      press_confirmed = 0U;
      high_samples = 0U;
    }
  }
}

void App_Init(void)
{
  app_tick_ms = 0U;
  key_candidate = 0U;
  sample_ms = 0U;
  key_tracking = 0U;
  press_confirmed = 0U;
  low_samples = 0U;
  high_samples = 0U;
  SetMode(APP_MODE_ON, 0U);
#if APP_FIXED_CCR >= 0
  __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, APP_FIXED_CCR);
#endif
  /* HAL PWM_ConfigChannel enables OC1PE; make the requirement explicit.
   * Transfer the initial CCR before starting to avoid one incorrect cycle. */
  __HAL_TIM_ENABLE_OCxPRELOAD(&htim10, TIM_CHANNEL_1);
  if (HAL_TIM_GenerateEvent(&htim10, TIM_EVENTSOURCE_UPDATE) != HAL_OK)
    Error_Handler();
  if (HAL_TIM_PWM_Start(&htim10, TIM_CHANNEL_1) != HAL_OK) Error_Handler();
  /* HAL init's UG can leave UIF set: remove it before the first 1 ms IRQ. */
  __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);
  if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK) Error_Handler();
}

void App_Process(void)
{
  uint32_t now, elapsed, phase, ccr;
  uint8_t candidate;
  uint32_t primask = __get_PRIMASK();
  __disable_irq();
  now = app_tick_ms;
  candidate = key_candidate;
  key_candidate = 0U;
  __set_PRIMASK(primask);            /* Restore, do not blindly enable IRQs. */

#if APP_FIXED_CCR >= 0
  /* Test target never runs logic that could overwrite the selected CCR. */
  (void)now; (void)candidate; (void)elapsed; (void)phase; (void)ccr;
  return;
#else
  if (candidate != 0U) key_tracking = 1U;
  SampleKey(now);
  elapsed = now - mode_started_ms;   /* Unsigned subtraction handles wrap. */
  if (app_mode == APP_MODE_ON) {
    ccr = APP_PWM_MAX;
  } else if (app_mode == APP_MODE_BLINK) {
    ccr = ((elapsed / APP_BLINK_INTERVAL_MS) & 1U) ? 0U : APP_PWM_MAX;
  } else {
    /* No endpoint dwell: 200 updates up + 200 down = one complete cycle.
     * Repeated calls within one interval keep CCR unchanged. If stalled,
     * jump to the elapsed-time position instead of running a catch-up loop. */
    phase = (elapsed / APP_BREATH_INTERVAL_MS) % (2U * APP_PWM_MAX / APP_BREATH_STEP);
    if (phase <= APP_PWM_MAX / APP_BREATH_STEP) ccr = phase * APP_BREATH_STEP;
    else ccr = 2U * APP_PWM_MAX - phase * APP_BREATH_STEP;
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
