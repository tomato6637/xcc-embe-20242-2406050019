/**
 * @file    app.h
 * @brief   应用层与 LCD 显示接口。
 *
 * 屏幕 320x240,RGB565;字号 scale=1 时每字符 8x16 像素。
 */
#ifndef APP_H
#define APP_H
#include "main.h"

/* 常用 RGB565 颜色。 */
#define LCD_BLACK 0x0000U
#define LCD_BLUE  0x001FU
#define LCD_GREEN 0x07E0U
#define LCD_RED   0xF800U
#define LCD_WHITE 0xFFFFU

void App_Init(void);   /* 初始化硬件、清屏、打印 BOOT 信息 */
void App_Task(void);   /* 主循环调用:串口收帧、按键、DHT11、刷新显示 */

void Display_Init(void);   /* 面板初始化并整屏填白 */
void Display_Fill(int x, int y, int w, int h, uint16_t color);
void Display_Text(int x, int y, const char *text, int scale, uint16_t fg, uint16_t bg);

/* 校时帧合法性检查:日期、星期、时间范围,含闰年判断。 */
int Clock_Valid(const uint8_t packet[7]);

#endif
