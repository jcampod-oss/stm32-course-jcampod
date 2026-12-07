// lcd.c
// LCD por I2C con el adaptador PCF8574, en modo de 4 bits
// Cada byte se manda en dos partes y una pantalla completa sale en un solo envio por DMA
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "i2c_bus.h"
#include "ds1307.h"
#include "servo.h"
#include "adc.h"
#include "lcd.h"

// Bits del PCF8574
#define LCD_BIT_RS              0x01U // P0: 1 = caracter, 0 = comando
#define LCD_BIT_E               0x04U // P2: enable
#define LCD_BIT_LUZ             0x08U // P3: luz de fondo encendida

// Comandos del HD44780
#define LCD_CMD_BORRAR          0x01U // borra la pantalla (tarda ~1.5 ms)
#define LCD_CMD_ENTRADA         0x06U // el cursor avanza a la derecha, sin mover la pantalla
#define LCD_CMD_APAGAR          0x08U // pantalla apagada
#define LCD_CMD_PRENDER         0x0CU // pantalla prendida, sin cursor ni parpadeo
#define LCD_CMD_FUNCION         0x28U // 4 bits, 2 lineas, letras de 5x8
#define LCD_CMD_LINEA_1         0x80U // cursor al inicio de la linea 1 (DDRAM 0x00)
#define LCD_CMD_LINEA_2         0xC0U // cursor al inicio de la linea 2 (DDRAM 0x40)

// Tamanos
#define LCD_COLUMNAS            16U // caracteres por linea
#define LCD_BUFFER_TAMANO       136U // 2 lineas x (1 comando + 16 caracteres) x 4 bytes
#define LCD_ESPERA_MS           50U // espera maxima por envio en el arranque
#define LCD_NUM_PANTALLAS       3U // hora, servo, joystick
#define ADC_MILIVOLTIOS_MAX     3300U // 4095 = 3.3 V (VREF+ = VDDA de la Nucleo)
#define ADC_CUENTA_MAX          4095U // 12 bits

// Variables privadas: el buffer es static porque el DMA lo lee despues de salir de la funcion
static uint8_t  lcd_buffer[LCD_BUFFER_TAMANO]; // bytes que van al PCF8574
static uint16_t lcd_largo = 0U; // cuantos bytes hay en el buffer
static bool     lcd_ok = false; // la LCD contesto en el arranque
static bool     lcd_enviando = false; // hay una pantalla saliendo por DMA
static uint32_t lcd_pantalla = 0U; // pantalla que se muestra (0, 1 o 2)

// Funciones privadas
static void lcd_poner_nibble(uint8_t nibble, uint8_t rs);
static void lcd_poner_byte(uint8_t valor, uint8_t rs);
static void lcd_poner_linea(uint8_t comando_linea, const char *texto);
static bool lcd_init_mandar(uint32_t pausa_ms);
static void lcd_armar_pantalla(char *linea1, char *linea2, size_t tamano);

// Arrancando la LCD (antes del while(1)): la secuencia de 4 bits del HD44780
// Cada paso va por DMA y se espera su fin con limite de tiempo
// Aqui SI se usa HAL_Delay: el HD44780 necesita pausas entre los primeros comandos
void lcd_init(void)
{
    lcd_ok = false; // hasta que conteste
    HAL_Delay(50U); // el HD44780 pide mas de 40 ms desde que tiene alimentacion

    // Paso 0: todas las salidas en 0 con la luz prendida (tambien prueba si el PCF8574 contesta)
    lcd_buffer[0] = LCD_BIT_LUZ; // E = 0, RS = 0, luz prendida
    lcd_largo = 1U; // un solo byte
    if (lcd_init_mandar(1U) == false) {
        return; // no contesto: la LCD queda apagada y el resto del programa sigue
    }

    // Pasos 1 a 3: tres veces 0x3 (modo de 8 bits) para que quede en un estado conocido
    lcd_largo = 0U;
    lcd_poner_nibble(0x03U, 0U); // primer 0x3
    if (lcd_init_mandar(5U) == false) { // mas de 4.1 ms
        return;
    }
    lcd_largo = 0U;
    lcd_poner_nibble(0x03U, 0U); // segundo 0x3
    if (lcd_init_mandar(1U) == false) { // mas de 100 us
        return;
    }
    lcd_largo = 0U;
    lcd_poner_nibble(0x03U, 0U); // tercer 0x3
    if (lcd_init_mandar(1U) == false) {
        return;
    }

    // Paso 4: 0x2 pasa a modo de 4 bits
    lcd_largo = 0U;
    lcd_poner_nibble(0x02U, 0U); // desde aqui cada byte va en dos nibbles
    if (lcd_init_mandar(1U) == false) {
        return;
    }

    // Paso 5: configuracion final, todo en un solo envio por DMA
    lcd_largo = 0U;
    lcd_poner_byte(LCD_CMD_FUNCION, 0U); // 4 bits, 2 lineas, 5x8
    lcd_poner_byte(LCD_CMD_APAGAR, 0U); // pantalla apagada mientras se configura
    lcd_poner_byte(LCD_CMD_BORRAR, 0U); // borrar todo
    if (lcd_init_mandar(2U) == false) { // borrar tarda ~1.5 ms
        return;
    }
    lcd_largo = 0U;
    lcd_poner_byte(LCD_CMD_ENTRADA, 0U); // el cursor avanza solo
    lcd_poner_byte(LCD_CMD_PRENDER, 0U); // pantalla prendida sin cursor
    if (lcd_init_mandar(1U) == false) {
        return;
    }

    lcd_ok = true; // la LCD quedo lista
    lcd_pantalla = 0U; // empieza en la pantalla de la hora
}

// Armando la pantalla que toca y mandandola por DMA
bool lcd_actualizar(void)
{
    char linea1[LCD_COLUMNAS + 1U]; // texto de la linea 1 (+1 para el '\0')
    char linea2[LCD_COLUMNAS + 1U]; // texto de la linea 2

    if (lcd_ok == false) {
        return false; // la LCD no contesto en el arranque: no se intenta (presionar RESET)
    }
    if ((lcd_enviando == true) || (i2c_bus_libre() == false)) {
        return false; // el buffer todavia se esta mandando o el bus esta ocupado
    }

    // Escribiendo el texto y pasandolo a bytes del PCF8574
    lcd_armar_pantalla(linea1, linea2, sizeof linea1);
    lcd_largo = 0U;
    lcd_poner_linea(LCD_CMD_LINEA_1, linea1); // comando de posicion + 16 caracteres
    lcd_poner_linea(LCD_CMD_LINEA_2, linea2); // comando de posicion + 16 caracteres

    if (i2c_bus_enviar(I2C_DUENO_LCD, LCD_DIRECCION, lcd_buffer, lcd_largo) == false) {
        return false; // el bus se ocupo, se intenta en el siguiente tick
    }
    lcd_enviando = true; // el buffer es del DMA hasta que termine
    return true;
}

// Pasando a la siguiente pantalla (la llama el boton del joystick)
void lcd_siguiente_pantalla(void)
{
    lcd_pantalla++; // siguiente pantalla
    if (lcd_pantalla >= LCD_NUM_PANTALLAS) {
        lcd_pantalla = 0U; // despues de la ultima vuelve a la primera
    }
}

// El DMA del I2C termino (o fallo): el buffer vuelve a estar libre
void lcd_transferencia_terminada(void)
{
    lcd_enviando = false;
}

// Revisando si la LCD contesto en el arranque
bool lcd_presente(void)
{
    return lcd_ok;
}

// Agregando un nibble al buffer: 2 bytes, con E = 1 y luego E = 0 (el HD44780 lee al bajar E)
static void lcd_poner_nibble(uint8_t nibble, uint8_t rs)
{
    uint8_t dato = (uint8_t)(((nibble & 0x0FU) << 4U) | LCD_BIT_LUZ | rs); // D4..D7 arriba, luz y RS abajo

    if ((lcd_largo + 2U) > LCD_BUFFER_TAMANO) {
        return; // no cabe (no deberia pasar)
    }
    lcd_buffer[lcd_largo] = (uint8_t)(dato | LCD_BIT_E); // E = 1
    lcd_largo++;
    lcd_buffer[lcd_largo] = dato; // E = 0: aqui el HD44780 lee el nibble
    lcd_largo++;
}

// Agregando un byte completo (comando o caracter): primero el nibble alto y despues el bajo
static void lcd_poner_byte(uint8_t valor, uint8_t rs)
{
    lcd_poner_nibble((uint8_t)(valor >> 4U), rs); // nibble alto
    lcd_poner_nibble((uint8_t)(valor & 0x0FU), rs); // nibble bajo
}

// Agregando una linea: el comando que pone el cursor y 16 caracteres (rellena con espacios)
static void lcd_poner_linea(uint8_t comando_linea, const char *texto)
{
    uint32_t i = 0U; // columna
    bool fin_texto = false; // ya se acabo el texto, lo demas son espacios

    lcd_poner_byte(comando_linea, 0U); // RS = 0: es un comando
    for (i = 0U; i < LCD_COLUMNAS; i++) {
        if (texto[i] == '\0') {
            fin_texto = true; // desde aqui se rellena
        }
        if (fin_texto == true) {
            lcd_poner_byte((uint8_t)' ', LCD_BIT_RS); // espacio para borrar lo viejo
        } else {
            lcd_poner_byte((uint8_t)texto[i], LCD_BIT_RS); // RS = 1: es un caracter
        }
    }
}

// Mandando el buffer en el arranque, esperando su fin y haciendo la pausa que pide el HD44780
static bool lcd_init_mandar(uint32_t pausa_ms)
{
    if (i2c_bus_enviar(I2C_DUENO_LCD, LCD_DIRECCION, lcd_buffer, lcd_largo) == false) {
        return false; // el bus estaba ocupado
    }
    if (i2c_bus_esperar_fin(LCD_ESPERA_MS) == false) {
        return false; // la LCD no contesto (direccion equivocada o mal conectada)
    }
    HAL_Delay(pausa_ms); // pausa del HD44780 (solo en el arranque)
    return true;
}

// Escribiendo el texto de las dos lineas segun la pantalla que toca
static void lcd_armar_pantalla(char *linea1, char *linea2, size_t tamano)
{
    char hora[9]; // "hh:mm:ss" + '\0'
    char fecha[9]; // "dd/mm/aa" + '\0'
    uint32_t x = 0U; // promedio del eje X
    uint32_t y = 0U; // promedio del eje Y

    if (lcd_pantalla == 0U) {
        // Pantalla 0: hora y fecha del DS1307
        if (ds1307_datos_validos() == false) {
            (void)snprintf(linea1, tamano, "RTC sin datos"); // el DS1307 no contesta
            (void)snprintf(linea2, tamano, "revise cables");
        } else {
            ds1307_texto_hora(hora, sizeof hora);
            ds1307_texto_fecha(fecha, sizeof fecha);
            (void)snprintf(linea1, tamano, "Hora   %s", hora);
            if (ds1307_reloj_detenido() == true) {
                (void)snprintf(linea2, tamano, "Reloj detenido"); // CH = 1, usar settime
            } else {
                (void)snprintf(linea2, tamano, "Fecha  %s", fecha);
            }
        }
    } else if (lcd_pantalla == 1U) {
        // Pantalla 1: el servo
        (void)snprintf(linea1, tamano, "Servo %3lu grados", (unsigned long)servo_get_angulo());
        if (servo_barrido_activo() == true) {
            (void)snprintf(linea2, tamano, "Barrido: si");
        } else {
            (void)snprintf(linea2, tamano, "Barrido: no");
        }
    } else {
        // Pantalla 2: el joystick (promedio de las 512 muestras de la ultima captura)
        if (adc_hay_captura() == false) {
            (void)snprintf(linea1, tamano, "Joystick");
            (void)snprintf(linea2, tamano, "sin captura");
        } else {
            x = adc_get_promedio_x();
            y = adc_get_promedio_y();
            if (x > ADC_CUENTA_MAX) {
                x = ADC_CUENTA_MAX; // un dato de 12 bits nunca pasa de 4095 (asi caben 16 columnas)
            }
            if (y > ADC_CUENTA_MAX) {
                y = ADC_CUENTA_MAX;
            }
            (void)snprintf(linea1, tamano, "X %4lu  %4lu mV", (unsigned long)x,
                           (unsigned long)((x * ADC_MILIVOLTIOS_MAX) / ADC_CUENTA_MAX)); // cuenta y milivoltios
            (void)snprintf(linea2, tamano, "Y %4lu  %4lu mV", (unsigned long)y,
                           (unsigned long)((y * ADC_MILIVOLTIOS_MAX) / ADC_CUENTA_MAX));
        }
    }
}
