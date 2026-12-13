#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct { struct { int Mode; } Init; } DMA_HandleTypeDef;
typedef struct { DMA_HandleTypeDef *hdmarx, *hdmatx; } SPI_HandleTypeDef;
typedef struct { int unused; } GPIO_TypeDef;
typedef struct { uint32_t counter; bool running; } TIM_HandleTypeDef;
static struct { uint32_t IMR; } exti;
#define EXTI (&exti)
#define __get_PRIMASK() 0U
#define __disable_irq() ((void)0)
#define __set_PRIMASK(mask) ((void)(mask))
#define __DMB() ((void)0)
#define __HAL_GPIO_EXTI_CLEAR_IT(pin) ((void)(pin))
#define __HAL_TIM_GET_COUNTER(timer) ((timer)->counter)
#define __HAL_TIM_SET_COUNTER(timer, value) ((timer)->counter = (value))
#define HAL_OK 0
#define DMA_NORMAL 0
#define HAL_Delay(ms) ((void)(ms))
#define HAL_TIM_Base_Stop(timer) ((timer)->running = false)
static int HAL_TIM_Base_Start(TIM_HandleTypeDef *timer)
{
    if (timer->running) return 1;
    timer->running = true;
    return HAL_OK;
}
static bool dma_ready = true;
#define HAL_SPI_DMAStop(spi) HAL_OK
#define HAL_SPI_Abort(spi) HAL_OK
#define HAL_SPI_STATE_READY 1
#define HAL_DMA_STATE_READY 1
#define HAL_SPI_GetState(spi) 1
#define HAL_DMA_GetState(dma) dma_ready
