// refresco.h
// Timer de refresco (TIM10): un tick cada 500 ms que levanta las banderas del RTC, la LCD y el servo
// Autor: Juan Pablo Campo Dorian

#ifndef _REFRESCO_H_
#define _REFRESCO_H_

void refresco_init(void); // configura el TIM10 con interrupcion y lo arranca

#endif // _REFRESCO_H_
