// callbacks.h
// Banderas que levantan las interrupciones y lee la maquina de estados del main
// Autor: Juan Pablo Campo Dorian

#ifndef _CALLBACKS_H_
#define _CALLBACKS_H_

#include <stdint.h>

extern volatile uint8_t uart_rx_flag; // se lleno un bloque de recepcion
extern volatile uint8_t i2c_fin_flag; // termino una transferencia I2C
extern volatile uint8_t i2c_falla_flag; // el I2C aviso un error
extern volatile uint8_t adc_lleno_flag; // el DMA del ADC lleno el buffer (o hubo overrun)
extern volatile uint8_t rtc_leer_flag; // toca leer el RTC
extern volatile uint8_t lcd_flag; // toca refrescar la LCD
extern volatile uint8_t servo_paso_flag; // toca un paso del barrido
extern volatile uint8_t boton_flag; // cambio el pin del boton del joystick

#endif // _CALLBACKS_H_
