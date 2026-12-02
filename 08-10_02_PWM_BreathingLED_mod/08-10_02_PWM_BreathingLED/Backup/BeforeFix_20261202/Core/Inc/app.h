#ifndef APP_H
#define APP_H

typedef enum {
  APP_MODE_ON = 0,
  APP_MODE_BLINK,
  APP_MODE_BREATHE
} AppMode;

void App_Init(void);
void App_Process(void);

#endif
