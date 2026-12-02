#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* 5 ms x 200 steps x 2 = 2000 ms; 10 ms gives 4000 ms. */
#ifndef APP_BREATH_INTERVAL_MS
#define APP_BREATH_INTERVAL_MS 5U
#endif
#define APP_BREATH_STEP       4U
#define APP_PWM_MAX           800U
#define APP_BLINK_INTERVAL_MS 500U
#define APP_DEBOUNCE_MS       20U

/* -1: normal application; 0/200/400/800: fixed CCR test, effects disabled. */
#ifndef APP_FIXED_CCR
#define APP_FIXED_CCR (-1)
#endif
#if (APP_BREATH_INTERVAL_MS < 1) || (APP_BREATH_INTERVAL_MS > 1000)
#error Invalid breathing update interval
#endif
#if (APP_FIXED_CCR < -1) || (APP_FIXED_CCR > 800)
#error Fixed CCR must be -1 or within 0..800
#endif
#endif
