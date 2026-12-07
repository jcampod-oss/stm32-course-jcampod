// ds1307.c
// RTC externo DS1307 por I2C (direccion 0x68), siempre por DMA
// Los registros vienen en BCD, por eso se pasan a decimal
// Si el reloj esta detenido, ds1307_init() lo pone a andar
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "i2c_bus.h"
#include "ds1307.h"

// Constantes privadas
#define DS1307_REG_SEGUNDOS    0x00U // primer registro de la hora
#define DS1307_REG_DIA         0x04U // primer registro de la fecha (dia del mes)
#define DS1307_NUM_REGISTROS   7U // segundos, minutos, horas, dia de la semana, dia, mes, anio
#define DS1307_BIT_CH          0x80U // bit 7 del registro de segundos
#define DS1307_BIT_12H         0x40U // bit 6 del registro de horas (1 = modo 12 h)
#define DS1307_ESPERA_MS       50U // espera maxima en el arranque (la lectura dura ~1 ms)

// Hora y fecha por defecto si el reloj estaba detenido: 00:00:00 del 01/01/26
#define DEFECTO_DIA_SEMANA     1U 
#define DEFECTO_DIA            1U
#define DEFECTO_MES            1U
#define DEFECTO_ANIO           26U

// Variables privadas: los buffers del DMA son static porque el DMA los usa despues de salir
static uint8_t rtc_leido[DS1307_NUM_REGISTROS]; // lo que llega del DS1307 
static uint8_t rtc_escribir[DS1307_NUM_REGISTROS]; // lo que se le manda al DS1307 

static uint8_t rtc_hora = 0U; // hora ya en decimal
static uint8_t rtc_minuto = 0U;
static uint8_t rtc_segundo = 0U;
static uint8_t rtc_dia = 1U;
static uint8_t rtc_mes = 1U;
static uint8_t rtc_anio = 0U;
static bool    rtc_validos = false; // la ultima lectura salio bien
static bool    rtc_detenido = false; // CH estaba en 1

// Funciones privadas
static uint8_t bcd_a_decimal(uint8_t bcd);
static uint8_t decimal_a_bcd(uint32_t decimal);
static uint32_t dias_del_mes(uint32_t mes, uint32_t anio);

// Arrancando el DS1307 
void ds1307_init(void)
{
    if (ds1307_pedir_lectura() == false) {
        return; // el bus estaba ocupado (no deberia pasar en el arranque)
    }
    if (i2c_bus_esperar_fin(DS1307_ESPERA_MS) == false) {
        rtc_validos = false; // el DS1307 no contesto: se avisa en el mensaje de bienvenida
        return;
    }
    ds1307_guardar_lectura(); // pasando a decimal

    if (rtc_detenido == true) {
        // Reloj detenido (sin pila se pierde la hora): 00:00:00 del 01/01/26 con CH = 0
        rtc_escribir[0] = 0x00U; // segundos = 00 y CH = 0: el oscilador arranca
        rtc_escribir[1] = 0x00U; // minutos = 00
        rtc_escribir[2] = 0x00U; // horas = 00, bit 6 = 0 (modo 24 h)
        rtc_escribir[3] = DEFECTO_DIA_SEMANA; // dia de la semana, no se usa
        rtc_escribir[4] = decimal_a_bcd(DEFECTO_DIA); // dia 01
        rtc_escribir[5] = decimal_a_bcd(DEFECTO_MES); // mes 01
        rtc_escribir[6] = decimal_a_bcd(DEFECTO_ANIO); // anio 26
        if (i2c_bus_escribir_registros(I2C_DUENO_RTC_ESCRIBIR, DS1307_DIRECCION, DS1307_REG_SEGUNDOS,
                                       rtc_escribir, DS1307_NUM_REGISTROS) == true) {
            (void)i2c_bus_esperar_fin(DS1307_ESPERA_MS); // si falla, la siguiente lectura lo dira
        }
        rtc_detenido = false; // ya lo arrancamos
    }
}

// Pidiendo los 7 registros del DS1307 por DMA (desde el registro 00h)
bool ds1307_pedir_lectura(void)
{
    return i2c_bus_leer_registros(I2C_DUENO_RTC_LEER, DS1307_DIRECCION, DS1307_REG_SEGUNDOS,
                                  rtc_leido, DS1307_NUM_REGISTROS);
}

// Pasando lo que llego (BCD) a numeros normales. Se llama cuando el DMA termino
void ds1307_guardar_lectura(void)
{
    if ((rtc_leido[0] & DS1307_BIT_CH) != 0U) {
        rtc_detenido = true; // CH = 1: el reloj esta detenido
    } else {
        rtc_detenido = false; // CH = 0: el reloj esta andando
    }
    rtc_segundo = bcd_a_decimal(rtc_leido[0] & 0x7FU); // quitando el bit CH
    rtc_minuto  = bcd_a_decimal(rtc_leido[1] & 0x7FU); // el bit 7 siempre es 0
    if ((rtc_leido[2] & DS1307_BIT_12H) != 0U) {
        rtc_hora = bcd_a_decimal(rtc_leido[2] & 0x1FU); // modo 12 h (no lo usamos): sin AM/PM
    } else {
        rtc_hora = bcd_a_decimal(rtc_leido[2] & 0x3FU); // modo 24 h: bits 5..0
    }
    rtc_dia        = bcd_a_decimal(rtc_leido[4] & 0x3FU); // 1 a 31
    rtc_mes        = bcd_a_decimal(rtc_leido[5] & 0x1FU); // 1 a 12
    rtc_anio       = bcd_a_decimal(rtc_leido[6]); // 0 a 99
    rtc_validos    = true; // la lectura salio bien
}

// La lectura fallo: los datos guardados ya no sirven
void ds1307_marcar_sin_datos(void)
{
    rtc_validos = false;
}

// Revisando que la hora tenga sentido (formato 24 h)
bool ds1307_hora_valida(uint32_t hora, uint32_t minuto, uint32_t segundo)
{
    if ((hora > 23U) || (minuto > 59U) || (segundo > 59U)) {
        return false;
    }
    return true;
}

// Revisando que la fecha exista (anio 00 a 99 = 2000 a 2099, con bisiestos)
bool ds1307_fecha_valida(uint32_t dia, uint32_t mes, uint32_t anio)
{
    if ((anio > 99U) || (mes < 1U) || (mes > 12U) || (dia < 1U)) {
        return false;
    }
    if (dia > dias_del_mes(mes, anio)) {
        return false; // por ejemplo 31/04 o 29/02 en un anio que no es bisiesto
    }
    return true;
}

// Escribiendo la hora en los registros 00h a 02h por DMA (siempre con CH = 0 y modo 24 h)
bool ds1307_escribir_hora(uint32_t hora, uint32_t minuto, uint32_t segundo)
{
    if (i2c_bus_libre() == false) {
        return false; // no tocamos el buffer si el DMA todavia lo puede estar usando
    }
    rtc_escribir[0] = (uint8_t)(decimal_a_bcd(segundo) & 0x7FU); // segundos con CH = 0
    rtc_escribir[1] = decimal_a_bcd(minuto); // minutos
    rtc_escribir[2] = (uint8_t)(decimal_a_bcd(hora) & 0x3FU); // horas con bit 6 = 0 (24 h)
    return i2c_bus_escribir_registros(I2C_DUENO_RTC_ESCRIBIR, DS1307_DIRECCION, DS1307_REG_SEGUNDOS,
                                      rtc_escribir, 3U);
}

// Escribiendo la fecha en los registros 04h a 06h por DMA
bool ds1307_escribir_fecha(uint32_t dia, uint32_t mes, uint32_t anio)
{
    if (i2c_bus_libre() == false) {
        return false; // no tocamos el buffer si el DMA todavia lo puede estar usando
    }
    rtc_escribir[0] = decimal_a_bcd(dia); // dia del mes
    rtc_escribir[1] = decimal_a_bcd(mes); // mes
    rtc_escribir[2] = decimal_a_bcd(anio); // anio de dos cifras
    return i2c_bus_escribir_registros(I2C_DUENO_RTC_ESCRIBIR, DS1307_DIRECCION, DS1307_REG_DIA,
                                      rtc_escribir, 3U);
}

// Revisando si hay una lectura buena guardada
bool ds1307_datos_validos(void)
{
    return rtc_validos;
}

// Revisando si el reloj estaba detenido en la ultima lectura
bool ds1307_reloj_detenido(void)
{
    return rtc_detenido;
}

// Armando el texto de la hora: "hh:mm:ss"
void ds1307_texto_hora(char *texto, size_t tamano)
{
    (void)snprintf(texto, tamano, "%02u:%02u:%02u",
                   (unsigned int)rtc_hora, (unsigned int)rtc_minuto, (unsigned int)rtc_segundo);
}

// Armando el texto de la fecha: "dd/mm/aa"
void ds1307_texto_fecha(char *texto, size_t tamano)
{
    (void)snprintf(texto, tamano, "%02u/%02u/%02u",
                   (unsigned int)rtc_dia, (unsigned int)rtc_mes, (unsigned int)rtc_anio);
}

// Pasando un byte BCD a decimal: 0x59 -> 5 x 10 + 9 = 59
static uint8_t bcd_a_decimal(uint8_t bcd)
{
    return (uint8_t)(((bcd >> 4U) * 10U) + (bcd & 0x0FU)); // decenas en los 4 bits altos, unidades en los bajos
}

// Pasando un decimal de 0 a 99 a BCD: 59 -> 0x59
static uint8_t decimal_a_bcd(uint32_t decimal)
{
    return (uint8_t)(((decimal / 10U) << 4U) | (decimal % 10U)); // decenas arriba, unidades abajo
}

// Dias que tiene un mes (anio 00 a 99 = 2000 a 2099: bisiesto si es multiplo de 4)
static uint32_t dias_del_mes(uint32_t mes, uint32_t anio)
{
    if (mes == 2U) {
        if ((anio % 4U) == 0U) {
            return 29U; // febrero bisiesto (2000 tambien lo fue)
        }
        return 28U;
    }
    if ((mes == 4U) || (mes == 6U) || (mes == 9U) || (mes == 11U)) {
        return 30U;
    }
    return 31U;
}
