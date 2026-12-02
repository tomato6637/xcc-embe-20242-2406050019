"""Build the ASCII font and reuse this computer's existing ILI9341 sequence."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
root = Path(__file__).resolve().parents[1]
font = ImageFont.truetype('C:/Windows/Fonts/consola.ttf', 14)
rows = []
for i in range(32, 127):
    image = Image.new('1', (8, 16))
    ImageDraw.Draw(image).text((0, -1), chr(i), font=font, fill=1)
    rows.append('{' + ','.join(str(sum(int(image.getpixel((x, y))) << x for x in range(8))) for y in range(16)) + '}')
(root / 'Core/Inc/font8x16.h').write_text('/* Rasterized Consolas, 8x16, ASCII 32..126. */\nstatic const unsigned char font8x16[95][16] = {\n' + ',\n'.join(rows) + '\n};\n')
source = Path('E:/qianrushi/DSGLCD_Lab/Core/Src/main.c').read_text(errors='replace')
init = source[source.index('void lcd_send_cmd_data('):source.index('void window(')]
(root / 'Core/Src/display.c').write_text('''/**
 * @file    display.c
 * @brief   ILI9341(320x240) 并口屏驱动:FSMC NE4 上的命令/数据两条地址。
 *
 * 0x6C000000 写命令(A0=0),0x6C000080 写数据(A0=1);
 * 每次写高 8 位的像素/参数要占一个 16 位总线周期,时序由 FSMC 保证。
 */
#include "app.h"
#include "font8x16.h"

/* 命令寄存器(A0=0)与数据寄存器(A0=1)。 */
static void cmd(uint8_t c) { *(volatile uint16_t *)0x6c000000 = c; }
static void data(uint16_t d) { *(volatile uint16_t *)0x6c000080 = d; }

''' + init + '''
/* 设定矩形窗口,并把写指针回到左上角(0x2C 之后连续写即为像素数据)。
 * 结束坐标是 x+w-1 / y+h-1,所以 w、h 至少为 1。 */
static void lcd_set_window(int x, int y, int w, int h)
{
    cmd(0x2a); data(x >> 8); data(x); data((x + w - 1) >> 8); data(x + w - 1);
    cmd(0x2b); data(y >> 8); data(y); data((y + h - 1) >> 8); data(y + h - 1);
    cmd(0x2c);
}

void Display_Fill(int x, int y, int w, int h, uint16_t color)
{
    lcd_set_window(x, y, w, h);
    for (int i = 0; i < w * h; i++) data(color);
}

/* 逐字符绘制:每个字符占 8*scale x 16*scale 像素,
 * 按 font8x16 的点阵逐点写前景/背景色;超出右边界自动截断。 */
void Display_Text(int x, int y, const char *s, int scale, uint16_t fg, uint16_t bg)
{
    for (; *s && x + 8 * scale <= 320; s++, x += 8 * scale) {
        unsigned char c = (unsigned char)*s;

        if (c < 32 || c > 126) c = '?';      /* 字库只有可打印 ASCII */
        lcd_set_window(x, y, 8 * scale, 16 * scale);
        for (int py = 0; py < 16 * scale; py++)
            for (int px = 0; px < 8 * scale; px++)
                data((font8x16[c - 32][py / scale] & (1 << (px / scale))) ? fg : bg);
    }
}

void Display_Init(void)
{
    panel_init();
    Display_Fill(0, 0, 320, 240, LCD_WHITE);
}
''')
