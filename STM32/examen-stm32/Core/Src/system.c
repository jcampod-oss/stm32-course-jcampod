// system.c
// Reloj del micro a 100 MHz con el PLL, la LSE para el MCO1 y la funcion de error
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "system.h"

// Configurando el reloj del micro a 100 MHz
//  HSI 16 MHz -> /PLLM 8 -> 2 MHz -> xPLLN 100 -> 200 MHz -> /PLLP 2 -> 100 MHz = SYSCLK
//  AHB /1 = 100 MHz, APB1 /2 = 50 MHz (su maximo), APB2 /1 = 100 MHz
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef osc = {0}; // configuracion de los osciladores
    RCC_ClkInitTypeDef clk = {0}; // configuracion de los buses, empieza en ceros
    RCC_OscInitTypeDef osc_lse = {0}; // configuracion solo de la LSE

    __HAL_RCC_PWR_CLK_ENABLE(); // reloj para el PWR
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1); // aumentar la escale del voltaje para poder llegar a 100 MHz

    // 2. Prendiendo el HSI y el PLL
    osc.OscillatorType      = RCC_OSCILLATORTYPE_HSI; // solo el HSI en esta llamada
    osc.HSIState            = RCC_HSI_ON; // HSI encendido
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT; // calibracion de fabrica
    osc.PLL.PLLState        = RCC_PLL_ON; // PLL encendido
    osc.PLL.PLLSource       = RCC_PLLSOURCE_HSI; // el PLL sale del HSI
    osc.PLL.PLLM            = RELOJ_PLLM; // 16 MHz / 8 = 2 MHz
    osc.PLL.PLLN            = RELOJ_PLLN; // 2 MHz x 100 = 200 MHz
    osc.PLL.PLLP            = RCC_PLLP_DIV2; // 200 MHz / 2 = 100 MHz
    osc.PLL.PLLQ            = RELOJ_PLLQ; // 200 MHz / 5 = 40 MHz, NO la voy a usar
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
        Error_Handler(); // sin PLL  nos quedamos en el error
    }

    // 3. Pasando el reloj del sistema al PLL y repartiendo los buses
    clk.ClockType      = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2; // los 4 relojes
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK; // SYSCLK = PLL
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1; // HCLK = 100 MHz
    clk.APB1CLKDivider = RCC_HCLK_DIV2; // PCLK1 = 50 MHz, el maximo del APB1
    clk.APB2CLKDivider = RCC_HCLK_DIV1; // PCLK2 = 100 MHz
    if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_3) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }

    // 4. Prendiendo la LSE (cristal X2 de 32.768 kHz de la Nucleo) solo para verla en el MCO1
    osc_lse.OscillatorType = RCC_OSCILLATORTYPE_LSE; // solo la LSE en esta llamada
    osc_lse.LSEState       = RCC_LSE_ON; // LSE encendida
    osc_lse.PLL.PLLState   = RCC_PLL_NONE; // no tocar el PLL que ya esta andando
    (void)HAL_RCC_OscConfig(&osc_lse);
}

// Revisando si la LSE ya arranco
bool system_lse_lista(void)
{
    if (__HAL_RCC_GET_FLAG(RCC_FLAG_LSERDY) != 0U) { // revisando si la LSE ya oscila
        return true; // la LSE ya oscila
    }
    return false; // la LSE no esta lista (cristal ausente o todavia arrancando)
}

// Funcion de error, congela todo para que se note que algo fallo
void Error_Handler(void)
{
    __disable_irq(); // apagando las interrupciones, el LED de estado se queda quieto
    while (1) {
    }
}
