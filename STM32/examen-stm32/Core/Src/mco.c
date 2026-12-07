// mco.c
// MCO1 en PA8: saca una senal interna del micro (HSI, LSE o PLL) dividida de 1 a 5
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "system.h"
#include "mco.h"

// Constantes privadas
#define MCO_FUENTE_INICIAL    MCO_FUENTE_PLL // arranca mostrando el PLL
#define MCO_DIVISOR_INICIAL   4U // PLL / 4 = 25 MHz
#define MCO_HSI_HZ            16000000U // frecuencia del HSI
#define MCO_LSE_HZ            32768U // frecuencia del cristal LSE

// Variables privadas
static uint32_t mco_fuente  = MCO_FUENTE_INICIAL; // fuente que se esta mostrando
static uint32_t mco_divisor = MCO_DIVISOR_INICIAL; // preescaler que se esta usando

// Funciones privadas
static void     mco_aplicar(void);
static uint32_t mco_fuente_hal(uint32_t fuente);
static uint32_t mco_divisor_hal(uint32_t divisor);

// Configurando el MCO1 al arrancar
void mco_init(void)
{
    // La prendemos una vez para que PLL /1 y PLL /2 (100 y 50 MHz) tambien se puedan mostrar
    __HAL_RCC_SYSCFG_CLK_ENABLE(); // reloj para el SYSCFG
    HAL_EnableCompensationCell(); // activando la celda de compensacion de la velocidad de salida del MCO1

    mco_fuente  = MCO_FUENTE_INICIAL; // fuente de arranque
    mco_divisor = MCO_DIVISOR_INICIAL; // preescaler de arranque
    mco_aplicar(); // PA8 queda activo desde aqui y no se vuelve a apagar
}

// Cambiando la fuente del MCO1
bool mco_set_fuente(uint32_t fuente)
{
    if (fuente > MCO_FUENTE_PLL) {
        return false; // no es una de las tres fuentes
    }
    if ((fuente == MCO_FUENTE_LSE) && (system_lse_lista() == false)) {
        return false; // la LSE no esta lista: no la ponemos para no sacar una senal muerta
    }
    mco_fuente = fuente; // guardando la fuente nueva
    mco_aplicar(); // aplicando el cambio
    return true;
}

// Cambiando el preescaler del MCO1
bool mco_set_divisor(uint32_t divisor)
{
    if ((divisor < MCO_DIVISOR_MIN) || (divisor > MCO_DIVISOR_MAX)) {
        return false; // fuera de rango, el comando responde error
    }
    mco_divisor = divisor; // guardando el preescaler nuevo
    mco_aplicar(); // aplicando el cambio
    return true;
}

// Devolviendo la fuente actual
uint32_t mco_get_fuente(void)
{
    return mco_fuente;
}

// Devolviendo el preescaler actual
uint32_t mco_get_divisor(void)
{
    return mco_divisor;
}

// Calculando la frecuencia que deberia medir el osciloscopio en PA8
uint32_t mco_get_frecuencia_hz(void)
{
    uint32_t base_hz = 0U; // frecuencia de la fuente antes del preescaler

    if (mco_fuente == MCO_FUENTE_HSI) {
        base_hz = MCO_HSI_HZ; // 16 MHz
    } else if (mco_fuente == MCO_FUENTE_LSE) {
        base_hz = MCO_LSE_HZ; // 32768 Hz
    } else {
        base_hz = HAL_RCC_GetSysClockFreq(); // el PLL es el reloj del sistema: 100 MHz
    }
    return base_hz / mco_divisor; // dividiendo por el preescaler
}

// Devolviendo el nombre corto de una fuente
const char *mco_nombre_fuente(uint32_t fuente)
{
    if (fuente == MCO_FUENTE_HSI) {
        return "hsi";
    } else if (fuente == MCO_FUENTE_LSE) {
        return "lse";
    } else {
        return "pll";
    }
}

// Escribiendo la fuente y el preescaler
static void mco_aplicar(void)
{
    HAL_RCC_MCOConfig(RCC_MCO1, mco_fuente_hal(mco_fuente), mco_divisor_hal(mco_divisor)); // fuente y preescaler del MCO1
}

// Traduciendo nuestra fuente al valor de la HAL
static uint32_t mco_fuente_hal(uint32_t fuente)
{
    if (fuente == MCO_FUENTE_HSI) {
        return RCC_MCO1SOURCE_HSI; // MCO1 = 00
    } else if (fuente == MCO_FUENTE_LSE) {
        return RCC_MCO1SOURCE_LSE; // MCO1 = 01
    } else {
        return RCC_MCO1SOURCE_PLLCLK; // MCO1 = 11
    }
}

// Traduciendo el preescaler 1..5 al valor de la HAL
static uint32_t mco_divisor_hal(uint32_t divisor)
{
    switch (divisor) {
        case 2U:
            return RCC_MCODIV_2; // MCO1PRE = 100
        case 3U:
            return RCC_MCODIV_3; // MCO1PRE = 101
        case 4U:
            return RCC_MCODIV_4; // MCO1PRE = 110
        case 5U:
            return RCC_MCODIV_5; // MCO1PRE = 111
        default:
            return RCC_MCODIV_1; // MCO1PRE = 000, sin dividir
    }
}
