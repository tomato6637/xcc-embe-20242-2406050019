/* Compile the real app module against HAL stubs. No hardware timing is measured. */
#include <stdio.h>
#include "../Core/Src/app.c"

static void tick(unsigned count)
{
  while (count-- != 0U) {
    HAL_TIM_PeriodElapsedCallback(&htim6);
    App_Process();
  }
}
static void key(GPIO_PinState level)
{
  if (mock_key == GPIO_PIN_SET && level == GPIO_PIN_RESET)
    HAL_GPIO_EXTI_Callback(K1_Pin);
  mock_key = level;
}
static void press(void) { key(GPIO_PIN_RESET); tick(20); }
static void release(void) { key(GPIO_PIN_SET); tick(20); }

int main(void)
{
  unsigned i;
  uint32_t before;
  TIM_HandleTypeDef other = {&mock_other};
  App_Init();
#if APP_FIXED_CCR >= 0
  assert(mock_ccr == APP_FIXED_CCR);
  for (i=0; i<6; ++i) { press(); tick(2000); release(); }
  assert(mock_ccr == APP_FIXED_CCR);
#else
  assert(app_mode == APP_MODE_ON && mock_ccr == 800U);
  /* A callback alone never changes mode. Wrong pin/timer never act. */
  HAL_GPIO_EXTI_Callback(2U); HAL_TIM_PeriodElapsedCallback(&other);
  App_Process(); assert(app_mode == APP_MODE_ON);
  key(GPIO_PIN_RESET); App_Process(); assert(app_mode == APP_MODE_ON);
  tick(19); assert(app_mode == APP_MODE_ON);
  tick(1); assert(app_mode == APP_MODE_BLINK && mock_ccr == 800U);
  tick(499); assert(mock_ccr == 800U);
  tick(1); assert(mock_ccr == 0U);
  tick(500); assert(mock_ccr == 800U);
  tick(1000); assert(app_mode == APP_MODE_BLINK); /* 2 second hold */
  /* Release bounce does not rearm until 20 consecutive high samples. */
  key(GPIO_PIN_SET); tick(19); key(GPIO_PIN_RESET); tick(25);
  assert(app_mode == APP_MODE_BLINK);
  release();
  /* Low bounce cannot confirm a press. */
  key(GPIO_PIN_RESET); tick(19); key(GPIO_PIN_SET); tick(1);
  key(GPIO_PIN_RESET); tick(19); assert(app_mode == APP_MODE_BLINK);
  tick(1); assert(app_mode == APP_MODE_BREATHE && mock_ccr == 0U);
  before=app_tick_ms;
  for (i=1; i<=400U*APP_BREATH_INTERVAL_MS; ++i) {
    tick(1);
    assert(mock_ccr <= 800U);
    if (i==200U*APP_BREATH_INTERVAL_MS) assert(mock_ccr == 800U);
  }
  assert(mock_ccr == 0U && app_tick_ms-before==400U*APP_BREATH_INTERVAL_MS);
  release(); press(); assert(app_mode == APP_MODE_ON && mock_ccr == 800U);
  release();
  /* Two full additional cycles; holding and effects do not block service. */
  for (i=0; i<2; ++i) {
    press(); assert(app_mode == APP_MODE_BLINK); release();
    press(); assert(app_mode == APP_MODE_BREATHE); release();
    press(); assert(app_mode == APP_MODE_ON); release();
  }
  /* Unsigned tick wrap, plus missed samples must not count as stable samples. */
  app_tick_ms=UINT32_MAX-10U; App_Process();
  press(); assert(app_mode == APP_MODE_BLINK); release();
  key(GPIO_PIN_RESET); tick(10);
  for(i=0;i<1000;++i) HAL_TIM_PeriodElapsedCallback(&htim6);
  App_Process(); assert(app_mode == APP_MODE_BLINK);
  tick(18); assert(app_mode == APP_MODE_BLINK);
  tick(1); assert(app_mode == APP_MODE_BREATHE);
  /* Critical section preserves an already-masked caller. */
  mock_primask=1U; App_Process(); assert(mock_primask==1U); mock_primask=0U;
#endif
  puts("PASS: app behavior (HAL stubs; not a board measurement)");
  return 0;
}
