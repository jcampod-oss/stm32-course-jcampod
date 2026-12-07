// uart.h
// USART2 con DMA: recepcion en dos bloques, transmision por DMA y armado de lineas
// Autor: Juan Pablo Campo Dorian

#ifndef _UART_H_
#define _UART_H_

#include <stdbool.h>
#include <stdint.h>

void uart_init(void); // configura la USART2, los dos DMA y arranca la recepcion
void uart_isr_bloque_recibido(uint16_t cantidad); // solo callbacks.c: un bloque termino (IDLE o lleno)
void uart_isr_tx_terminado(void); // solo callbacks.c: el DMA de TX termino
void uart_isr_error(void); // solo callbacks.c: error de la UART, rearma la recepcion
bool uart_hay_bloque_listo(void); // true si hay un bloque con bytes sin procesar
void uart_procesar_bloques(void); // pasa los bytes de los bloques listos a la linea
bool uart_linea_lista(void); // true si llego un Enter
bool uart_tomar_linea(char *destino, uint16_t tamano); // copia la linea y la libera; false si era muy larga
void uart_enviar_texto(const char *texto); // copia el texto al buffer de espera, no espera
bool uart_hay_pendiente(void); // hay texto esperando para salir
bool uart_tx_libre(void); // el DMA de TX termino
void uart_enviar_pendiente(void); // arranca HAL_UART_Transmit_DMA con el texto que espera

#endif // _UART_H_
