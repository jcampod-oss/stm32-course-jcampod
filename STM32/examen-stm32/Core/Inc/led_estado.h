// led_estado.h
// LED de estado en PH1: su propio timer (TIM4) lo cambia cada 250 ms por interrupcion
// Autor: Juan Pablo Campo Dorian

#ifndef _LED_ESTADO_H_
#define _LED_ESTADO_H_

void led_estado_init(void); // configura PH1 y el TIM4 y lo arranca
void led_estado_isr_cambiar(void); // solo la llama callbacks.c, desde la interrupcion del TIM4

#endif // _LED_ESTADO_H_
