/**
 * @file    app.h
 * @brief   应用层接口：常亮 / 闪烁 / 呼吸三种模式,由 K1 循环切换。
 */
#ifndef APP_H
#define APP_H

/* 模式按 常亮 -> 闪烁 -> 呼吸 -> 常亮 循环。
 * APP_MODE_COUNT 只用来取模,本身不是有效模式。 */
typedef enum {
  APP_MODE_ON = 0,   /* 常亮：CCR1 = APP_PWM_MAX,低有效占空比 0% */
  APP_MODE_BLINK,    /* 闪烁：每 APP_BLINK_INTERVAL_MS 翻转一次 */
  APP_MODE_BREATHE,  /* 呼吸：CCR1 每个 APP_BREATH_INTERVAL_MS 变化一格 */
  APP_MODE_COUNT
} AppMode;

void App_Init(void);    /* 配置 PWM、启动 1 ms 时基,并进入常亮模式 */
void App_Process(void); /* 主循环调用：取按键事件、消抖、刷新 CCR1 */

#endif
