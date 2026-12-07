// ds1307.h
// RTC externo DS1307 por I2C (direccion 0x68): leer y escribir hora y fecha
// Autor: Juan Pablo Campo Dorian

#ifndef _DS1307_H_
#define _DS1307_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void        ds1307_init(void); // lee el reloj; si estaba detenido (CH = 1) lo arranca con una hora por defecto
bool        ds1307_pedir_lectura(void); // arranca la lectura de los 7 registros por DMA; false si el bus esta ocupado
void        ds1307_guardar_lectura(void); // BCD -> decimal, al terminar el DMA
void        ds1307_marcar_sin_datos(void); // la lectura fallo: los datos guardados ya no sirven
bool        ds1307_hora_valida(uint32_t hora, uint32_t minuto, uint32_t segundo); // 0..23, 0..59, 0..59
bool        ds1307_fecha_valida(uint32_t dia, uint32_t mes, uint32_t anio); // fecha real de 2000 a 2099
bool        ds1307_escribir_hora(uint32_t hora, uint32_t minuto, uint32_t segundo); // false si el bus esta ocupado
bool        ds1307_escribir_fecha(uint32_t dia, uint32_t mes, uint32_t anio); // false si el bus esta ocupado
bool        ds1307_datos_validos(void); // true si la ultima lectura salio bien
bool        ds1307_reloj_detenido(void); // true si el bit CH estaba en 1 en la ultima lectura
void        ds1307_texto_hora(char *texto, size_t tamano); // "hh:mm:ss"
void        ds1307_texto_fecha(char *texto, size_t tamano); // "dd/mm/aa"

#endif // _DS1307_H_
