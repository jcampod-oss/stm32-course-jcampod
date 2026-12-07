// boton.h
// Boton del joystick en PC10: cambia la pantalla de la LCD
// Autor: Juan Pablo Campo Dorian

#ifndef _BOTON_H_
#define _BOTON_H_

#include <stdbool.h>

void boton_init(void); // configura PC10 con interrupcion en los dos flancos
bool boton_presion_valida(void); // true si el cambio del pin fue una presion de verdad y no un rebote

#endif // _BOTON_H_
