// refresco.c
// Timer de refresco (TIM10): un tick cada 500 ms
// En cada tick se levantan las banderas del RTC, la LCD y el servo
// Autor: Juan Pablo Campo Dorian

#include "stm32f4xx_hal.h"
#include "config.h"
#include "system.h"
#include "refresco.h"

// Variables privadas
static TIM_HandleTypeDef htim_refresco; // handle del timer, solo lo usa este archivo

// Configurando el timer de refresco
void refresco_init(void)
{
    // 1. Activando la senal de reloj del timer (no tiene pin)
    __HAL_RCC_TIM10_CLK_ENABLE(); // reloj para el TIM10

    // 2. Llenando el handle: 100 MHz / 10000 = 10 kHz; 10 kHz / 5000 = 2 Hz -> cada 500 ms
    htim_refresco.Instance               = REFRESCO_TIM; // usando el TIM10
    htim_refresco.Init.Prescaler         = REFRESCO_TIM_PSC; // 9999, va al registro PSC
    htim_refresco.Init.CounterMode       = TIM_COUNTERMODE_UP; // el TIM10 solo cuenta hacia arriba
    htim_refresco.Init.Period            = REFRESCO_TIM_ARR; // 4999, va al registro ARR
    htim_refresco.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1; // sin division extra
    htim_refresco.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; // el ARR nuevo entra al final del periodo

    // 3. Aplicando la configuracion
    if (HAL_TIM_Base_Init(&htim_refresco) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }

    // 4. Habilitando la interrupcion en el NVIC
    HAL_NVIC_SetPriority(REFRESCO_TIM_IRQ, PRIO_REFRESCO, 0U); // prioridad del TIM10
    HAL_NVIC_EnableIRQ(REFRESCO_TIM_IRQ); // habilitando la linea del NVIC

    // 5. Arrancando el timer con interrupcion
    if (HAL_TIM_Base_Start_IT(&htim_refresco) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
}

// Funcion de interrupcion del TIM10
// El vector se llama asi porque lo comparte con el update del TIM1, que no usamos
void TIM1_UP_TIM10_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim_refresco); // la HAL baja la bandera UIF y llama al callback
}
