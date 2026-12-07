// lcd.h
// LCD por I2C con el adaptador PCF8574
// Tres pantallas: hora/fecha del RTC, servo y joystick. Se cambian con el boton del joystick
// Autor: Juan Pablo Campo Dorian

#ifndef _LCD_H_
#define _LCD_H_

#include <stdbool.h>

void lcd_init(void); // secuencia de arranque del HD44780 (aqui se permite HAL_Delay, antes del while)
bool lcd_actualizar(void); // arma la pantalla que toca y la manda por DMA; false si no se mando
void lcd_transferencia_terminada(void); // el DMA del I2C termino de mandar la pantalla
bool lcd_presente(void); // true si la LCD contesto en el arranque
void lcd_siguiente_pantalla(void); // pasa a la siguiente pantalla

#endif // _LCD_H_
