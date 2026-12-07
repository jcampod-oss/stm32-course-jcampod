// boton.c
// Boton del joystick en PC10. La interrupcion solo levanta una bandera y el main
// revisa si fue una presion de verdad, ignorando los rebotes del boton
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "boton.h"

// Variables privadas
static bool     boton_suelto = true; // el boton estaba arriba
static uint32_t suelto_desde_ms = 0U; // cuando se solto por ultima vez

// Configurando el boton
void boton_init(void)
{
    GPIO_InitTypeDef gpio = {0}; // configuracion del pin, empieza en ceros

    // 1. Activando la senal de reloj del puerto
    __HAL_RCC_GPIOC_CLK_ENABLE(); // reloj para el GPIOC

    // 2. Configurando PC10 como entrada con interrupcion
    gpio.Pin  = BOTON_PIN; // pin PC10
    gpio.Mode = GPIO_MODE_IT_RISING_FALLING; // interrupcion al presionar y al soltar
    gpio.Pull = GPIO_PULLUP; // suelto = 1, presionado = 0
    HAL_GPIO_Init(BOTON_PUERTO, &gpio); // aplicando la configuracion

    // 3. Activando la interrupcion en el NVIC
    HAL_NVIC_SetPriority(BOTON_IRQ, PRIO_BOTON, 0U); // prioridad del boton
    HAL_NVIC_EnableIRQ(BOTON_IRQ); // habilitando la linea del NVIC
}

// Revisando si el ultimo cambio del pin fue una presion de verdad
// Solo se acepta si el boton estuvo suelto un rato antes, asi los rebotes no cuentan
bool boton_presion_valida(void)
{
    uint32_t ahora = HAL_GetTick(); // tiempo actual en ms

    if (HAL_GPIO_ReadPin(BOTON_PUERTO, BOTON_PIN) == GPIO_PIN_SET) {
        boton_suelto = true; // el boton subio
        suelto_desde_ms = ahora; // anotando cuando
        return false;
    }
    if ((boton_suelto == false) || ((ahora - suelto_desde_ms) < BOTON_ANTIRREBOTE_MS)) {
        return false; // sigue presionado o es un rebote
    }
    boton_suelto = false; // presion aceptada
    return true;
}

// Funcion de interrupcion de las lineas EXTI 10 a 15
void EXTI15_10_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(BOTON_PIN); // la HAL baja la bandera y llama al callback
}
