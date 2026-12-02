/**
 * @file    clock_protocol.c
 * @brief   校时帧合法性校验。
 *
 * 这一层刻意不依赖 HAL:同一个函数既能在板子上跑,也能直接编到 PC 上
 * 做单元测试(tests/test_clock_protocol.py 就是这么用的)。
 *
 * 帧格式(7 字节):
 *   p[0] 年 0..99(实际年份 = 2000 + p[0])
 *   p[1] 月 1..12      p[2] 日 1..当月最大天数
 *   p[3] 星期 1..7(1 = 星期一)
 *   p[4] 时 0..23      p[5] 分 0..59      p[6] 秒 0..59
 */
#include <stdint.h>

/* 每月天数,2 月先按 28 天算,闰年再单独加 1。 */
static const uint8_t days_in_month[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

int Clock_Valid(const uint8_t p[7])
{
    /* 先筛掉明显越界的字段,后面的下标访问才安全。 */
    if (p[0] > 99 || p[1] < 1 || p[1] > 12 || p[3] < 1 || p[3] > 7 ||
        p[4] > 23 || p[5] > 59 || p[6] > 59) return 0;

    int year = 2000 + p[0];
    int month_days = days_in_month[p[1] - 1];

    /* 公历闰年:能被 4 整除,但整百年必须能被 400 整除。 */
    if (p[1] == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)) month_days++;

    return p[2] >= 1 && p[2] <= month_days;
}
