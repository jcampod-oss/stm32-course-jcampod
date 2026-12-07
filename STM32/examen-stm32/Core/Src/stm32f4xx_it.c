// stm32f4xx_it.c
// Aqui solo va el SysTick. Las demas funciones de interrupcion viven en el modulo
// dueno de su handle (led_estado.c, refresco.c, uart.c, i2c_bus.c, adc.c)
// Autor: Juan Pablo Campo Dorian

#include "stm32f4xx_hal.h"

// Interrupcion del SysTick (cada 1 ms), la HAL la usa para HAL_Delay y HAL_GetTick
void SysTick_Handler(void)
{
    HAL_IncTick(); // sumando 1 ms al contador de la HAL
}
