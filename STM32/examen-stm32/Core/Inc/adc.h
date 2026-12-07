// adc.h
// ADC1 con 2 canales (joystick X en PA4 e Y en PB0), 12 bits, disparado por el TIM2
// El DMA2 guarda los datos y despues se separan en adc_x[512] y adc_y[512]
// Autor: Juan Pablo Campo Dorian

#ifndef _ADC_H_
#define _ADC_H_

#include <stdbool.h>
#include <stdint.h>

#define ADC_MUESTRAS   512U // datos por canal en cada captura

void     adc_init(void); // pines, TIM2, ADC1, DMA2 y arranca la primera captura
void     adc_separar_canales(void); // buffer intercalado -> adc_x[512], adc_y[512]; arranca otra captura
void     adc_isr_error(void); // solo callbacks.c: hubo overrun, esta captura no sirve
bool     adc_set_frecuencia(uint32_t frecuencia_hz); // cambia el ARR del TIM2; false si esta fuera de rango
uint32_t adc_get_frecuencia(void); // frecuencia de muestreo por canal, en Hz
bool     adc_pedir_volcado(void); // lo llama el comando adc: la siguiente captura se manda por la UART
bool     adc_volcado_ocupado(void); // true si hay un volcado pedido o andando
bool     adc_volcado_activo(void); // true si se estan mandando lineas del volcado
void     adc_enviar_trozo(void); // manda unas lineas del volcado
bool     adc_hay_captura(void); // true si ya hay al menos una captura completa
uint32_t adc_get_promedio_x(void); // promedio de las 512 muestras de X (0 a 4095)
uint32_t adc_get_promedio_y(void); // promedio de las 512 muestras de Y (0 a 4095)

#endif // _ADC_H_
