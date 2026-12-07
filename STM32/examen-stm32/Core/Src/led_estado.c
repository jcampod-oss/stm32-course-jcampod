// led_estado.c
// LED de estado en PH1: el TIM4 lo cambia cada 250 ms por interrupcion
// No pasa por la maquina de estados, sigue parpadeando aunque el main este ocupado
// Autor: Juan Pablo Campo Dorian

#include "stm32f4xx_hal.h"
#include "config.h"
#include "system.h"
#include "led_estado.h"

// Variables privadas
static TIM_HandleTypeDef htim_led; // definir estructura del timer

// Configurando el LED de estado
void led_estado_init(void)
{
    GPIO_InitTypeDef gpio = {0}; // configuracion del pin, empieza en ceros

    // 1. Activando la senal de reloj del puerto y del timer
    __HAL_RCC_GPIOH_CLK_ENABLE(); // reloj para el GPIOH
    __HAL_RCC_TIM4_CLK_ENABLE(); // reloj para el TIM4

    // 2. Configurando PH1 como salida
    gpio.Pin   = LED_PIN; // pin PH1
    gpio.Mode  = GPIO_MODE_OUTPUT_PP; // salida push pull
    gpio.Pull  = GPIO_NOPULL; // sin pull up ni pull down
    gpio.Speed = GPIO_SPEED_FREQ_LOW; // velocidad baja
    HAL_GPIO_Init(LED_PUERTO, &gpio); // aplicando la configuracion

    // 3. Llenando el handle del timer: 100 MHz / 10000 = 10 kHz; 10 kHz / 2500 = 4 Hz
    htim_led.Instance               = LED_TIM; // usando el TIM4
    htim_led.Init.Prescaler         = LED_TIM_PSC; // 9999, va al registro PSC
    htim_led.Init.CounterMode       = TIM_COUNTERMODE_UP; // contar hacia arriba
    htim_led.Init.Period            = LED_TIM_ARR; // 2499, va al registro ARR
    htim_led.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1; // sin division extra
    htim_led.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; // el ARR nuevo entra al final del periodo

    // 4. Aplicando la configuracion
    if (HAL_TIM_Base_Init(&htim_led) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }

    // 5. Habilitando la interrupcion en el NVIC
    HAL_NVIC_SetPriority(LED_TIM_IRQ, PRIO_LED, 0U); // prioridad del TIM4
    HAL_NVIC_EnableIRQ(LED_TIM_IRQ); // habilitando la linea del NVIC

    // 6. Arrancando el timer con interrupcion
    if (HAL_TIM_Base_Start_IT(&htim_led) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
}

// Lo que se hace en cada interrupcion: una sola linea, sin esperas
void led_estado_isr_cambiar(void)
{
    HAL_GPIO_TogglePin(LED_PUERTO, LED_PIN); // cambiando PH1
}

// Funcion de interrupcion del TIM4
void TIM4_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim_led); // la HAL baja la bandera y llama al callback
}
