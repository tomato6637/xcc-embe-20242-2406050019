/**
 * @file    app_config.h
 * @brief   呼吸灯实验的可调参数,集中放在这里,改参数不必动逻辑代码。
 *
 * 时间换算(默认值):
 *   呼吸一格   APP_BREATH_INTERVAL_MS = 5 ms
 *   呼吸一级   APP_BREATH_STEP       = 4   (CCR 每次加/减 4)
 *   半个周期   APP_PWM_MAX / APP_BREATH_STEP = 200 格 = 1000 ms
 *   完整呼吸   2000 ms;把间隔改成 10 ms 即为 4000 ms
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* 5 ms x 200 格 x 2 = 2000 ms;10 ms 则是 4000 ms。 */
#ifndef APP_BREATH_INTERVAL_MS
#define APP_BREATH_INTERVAL_MS 5U
#endif
#define APP_BREATH_STEP       4U    /* 呼吸每一格的 CCR 增量 */
#define APP_PWM_MAX           800U  /* 等于 TIM10 的 ARR+1,即 100% 占空比 */
#define APP_BLINK_INTERVAL_MS 500U  /* 闪烁半周期:亮 500 ms、灭 500 ms */
#define APP_DEBOUNCE_MS       20U   /* 连续 20 次 1 ms 采样一致才算稳定 */

/* -1: 正常运行三种效果;
 * 0/200/400/800: 固定 CCR 的测试固件,效果逻辑被编译掉,只验证亮度档位。 */
#ifndef APP_FIXED_CCR
#define APP_FIXED_CCR (-1)
#endif

/* 下面两条只在参数被改坏时触发,报错信息保持英文以兼容各编译器。 */
#if (APP_BREATH_INTERVAL_MS < 1) || (APP_BREATH_INTERVAL_MS > 1000)
#error Invalid breathing update interval
#endif
#if (APP_FIXED_CCR < -1) || (APP_FIXED_CCR > 800)
#error Fixed CCR must be -1 or within 0..800
#endif

#endif
