// servo.h
// Servo con PWM de 50 Hz en PA6: angulo de 0 a 180 grados y barrido
// Autor: Juan Pablo Campo Dorian

#ifndef _SERVO_H_
#define _SERVO_H_

#include <stdbool.h>
#include <stdint.h>

#define SERVO_ANGULO_MAX   180U // angulo maximo que acepta el comando

void     servo_init(void); // configura PA6 y el TIM3 y deja el servo en 90 grados
bool     servo_set_angulo(uint32_t grados); // mueve el servo y para el barrido; false si es mayor de 180
void     servo_iniciar_barrido(void); // arranca el barrido 0 -> 180 -> 0 ...
void     servo_parar_barrido(void); // para el barrido donde este
void     servo_paso_barrido(void); // un paso del barrido; no hace nada si no hay barrido activo
uint32_t servo_get_angulo(void); // angulo actual en grados
uint32_t servo_get_pulso_us(void); // ancho del pulso actual en microsegundos
bool     servo_barrido_activo(void); // true si el barrido esta andando

#endif // _SERVO_H_
