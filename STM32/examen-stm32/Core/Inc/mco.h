// mco.h
// MCO1 en PA8: saca una senal interna del micro (HSI, LSE o PLL) dividida de 1 a 5
// Autor: Juan Pablo Campo Dorian

#ifndef _MCO_H_
#define _MCO_H_

#include <stdbool.h>
#include <stdint.h>

#define MCO_FUENTE_HSI     0U // oscilador interno de 16 MHz
#define MCO_FUENTE_LSE     1U // cristal de 32.768 kHz de la Nucleo
#define MCO_FUENTE_PLL     2U // salida del PLL, 100 MHz
#define MCO_DIVISOR_MIN    1U // preescaler minimo del MCO1
#define MCO_DIVISOR_MAX    5U // preescaler maximo del MCO1

void        mco_init(void); // MCO1 siempre activo desde el arranque (PLL / 4)
bool        mco_set_fuente(uint32_t fuente); // MCO_FUENTE_HSI / LSE / PLL; false si no se pudo
bool        mco_set_divisor(uint32_t divisor); // 1 a 5; false si esta fuera de rango
uint32_t    mco_get_fuente(void); // fuente actual
uint32_t    mco_get_divisor(void); // preescaler actual
uint32_t    mco_get_frecuencia_hz(void); // frecuencia que deberia verse en PA8
const char *mco_nombre_fuente(uint32_t fuente); // "hsi", "lse" o "pll"

#endif // _MCO_H_
