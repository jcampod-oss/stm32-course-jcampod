// i2c_bus.h
// I2C1 con DMA compartido por el DS1307 y la LCD: un solo dueno del bus a la vez
// Autor: Juan Pablo Campo Dorian

#ifndef _I2C_BUS_H_
#define _I2C_BUS_H_

#include <stdbool.h>
#include <stdint.h>

// Quien esta usando el bus
typedef enum {
    I2C_DUENO_NINGUNO,      // el bus esta libre
    I2C_DUENO_RTC_LEER,     // leyendo la hora del DS1307
    I2C_DUENO_RTC_ESCRIBIR, // escribiendo la hora o la fecha del DS1307
    I2C_DUENO_LCD,          // mandando una pantalla a la LCD
    NUM_I2C_DUENOS          // CENTINELA
} i2c_dueno_t;

void        i2c_bus_init(void); // configura I2C1, los dos DMA y las 4 lineas del NVIC
bool        i2c_bus_libre(void); // true si nadie esta usando el bus
i2c_dueno_t i2c_bus_dueno(void); // quien esta usando el bus ahora
void        i2c_bus_liberar(void); // la transferencia termino bien: el bus queda libre
bool        i2c_bus_falla_detectada(void); // true si la HAL no arranco o el dueno se demoro demasiado
void        i2c_bus_cerrar_falla(void); // guarda el error, reinicia el I2C y libera el bus
uint32_t    i2c_bus_ultimo_error(void); // codigo de error de la HAL de la ultima falla
uint32_t    i2c_bus_fallas_seguidas(i2c_dueno_t dueno); // cuantas veces seguidas ha fallado ese dueno
const char *i2c_bus_nombre_dueno(i2c_dueno_t dueno); // "rtc read", "rtc write" o "lcd"
bool        i2c_bus_esperar_fin(uint32_t limite_ms); // SOLO antes del while(1): espera el fin con limite

// Arrancan una transferencia por DMA. Devuelven false si el bus estaba ocupado.
// La direccion es la de 7 bits (por ejemplo 0x68); aqui se corre 1 bit como pide la HAL.
bool i2c_bus_leer_registros(i2c_dueno_t dueno, uint16_t direccion, uint16_t registro,
                            uint8_t *datos, uint16_t cantidad);
bool i2c_bus_escribir_registros(i2c_dueno_t dueno, uint16_t direccion, uint16_t registro,
                                uint8_t *datos, uint16_t cantidad);
bool i2c_bus_enviar(i2c_dueno_t dueno, uint16_t direccion, uint8_t *datos, uint16_t cantidad);

#endif // _I2C_BUS_H_
