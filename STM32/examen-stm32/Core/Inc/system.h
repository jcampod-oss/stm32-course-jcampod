// system.h
// Reloj del micro a 100 MHz con el PLL, la LSE para el MCO1 y la funcion de error
// Autor: Juan Pablo Campo Dorian

#ifndef _SYSTEM_H_
#define _SYSTEM_H_

#include <stdbool.h>

void SystemClock_Config(void); // HSI -> PLL -> 100 MHz, y prende la LSE en una llamada aparte
void Error_Handler(void); // apaga las interrupciones y se queda pegado en un bucle
bool system_lse_lista(void); // true si la LSE (cristal de 32.768 kHz) ya arranco

#endif // _SYSTEM_H_
