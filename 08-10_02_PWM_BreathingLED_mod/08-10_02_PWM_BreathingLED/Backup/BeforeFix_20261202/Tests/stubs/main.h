#ifndef TEST_MAIN_H
#define TEST_MAIN_H
#include <stdint.h>
#include <assert.h>
typedef struct { unsigned dummy; } TIM_TypeDef;
typedef struct { TIM_TypeDef *Instance; } TIM_HandleTypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
static TIM_TypeDef mock_tim6, mock_tim10, mock_other;
#define TIM6 (&mock_tim6)
#define TIM10 (&mock_tim10)
#define K1_Pin 1U
#define K1_GPIO_Port ((void *)0)
#define TIM_CHANNEL_1 0U
#define TIM_FLAG_UPDATE 1U
#define TIM_EVENTSOURCE_UPDATE 1U
#define HAL_OK 0
static uint32_t mock_ccr, mock_primask;
static GPIO_PinState mock_key = GPIO_PIN_SET;
static GPIO_PinState HAL_GPIO_ReadPin(void *port, uint16_t pin)
{ (void)port; (void)pin; return mock_key; }
static uint32_t __get_PRIMASK(void) { return mock_primask; }
static void __disable_irq(void) { mock_primask = 1U; }
static void __set_PRIMASK(uint32_t mask) { mock_primask = mask; }
static int HAL_TIM_PWM_Start(TIM_HandleTypeDef *t, uint32_t c)
{ assert(t->Instance == TIM10); (void)c; return HAL_OK; }
static int HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *t)
{ assert(t->Instance == TIM6); return HAL_OK; }
static int HAL_TIM_GenerateEvent(TIM_HandleTypeDef *t, uint32_t e)
{ assert(t->Instance == TIM10); (void)e; return HAL_OK; }
#define __HAL_TIM_SET_COMPARE(t,c,v) ((void)(t), (void)(c), mock_ccr=(v))
#define __HAL_TIM_ENABLE_OCxPRELOAD(t,c) ((void)(t), (void)(c))
#define __HAL_TIM_GENERATE_EVENT(t,e) ((void)(t), (void)(e))
#define __HAL_TIM_CLEAR_FLAG(t,f) ((void)(t), (void)(f))
static void Error_Handler(void) { assert(0); }
#endif
