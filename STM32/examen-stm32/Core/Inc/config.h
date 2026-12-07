// config.h
// Todos los pines, perifericos, DMA, prioridades y valores de los timers
// Autor: Juan Pablo Campo Dorian

#ifndef _CONFIG_H_
#define _CONFIG_H_

#include "stm32f4xx_hal.h"

// ---------------------------------------------------------------- RELOJ
// HSI 16 MHz / PLLM 8 = 2 MHz; x PLLN 100 = 200 MHz (VCO); / PLLP 2 = 100 MHz = SYSCLK
#define RELOJ_PLLM          8U // 16 MHz / 8 = 2 MHz
#define RELOJ_PLLN          100U // 2 MHz x 100 = 200 MHz en el VCO
#define RELOJ_PLLQ          5U // 200 MHz / 5 = 40 MHz para USB/SDIO, que no se usan
#define RELOJ_SYSCLK_HZ     100000000U // frecuencia final del procesador
#define RELOJ_TIMERS_HZ     100000000U // todos los timers reciben 100 MHz (APB1 x2 y APB2 x1)

// ---------------------------------------------------------------- PRIORIDADES NVIC
// 0 es la mas urgente. El SysTick va en 0
#define PRIO_ADC            1U // DMA2 stream 0 y ADC: lo mas de tiempo real
#define PRIO_UART           2U // USART2 y sus dos streams: no perder comandos
#define PRIO_I2C            3U // I2C1 (eventos y errores) y sus dos streams
#define PRIO_REFRESCO       4U // TIM10, solo levanta banderas
#define PRIO_LED            5U // TIM4, el LED de estado
#define PRIO_BOTON          6U // boton del joystick, lo que menos afan tiene

// ---------------------------------------------------------------- LED DE ESTADO
// 100 MHz / (9999 + 1) = 10 kHz; 10 kHz / (2499 + 1) = 4 Hz -> cambia cada 250 ms
#define LED_PUERTO          GPIOH // puerto del LED de estado
#define LED_PIN             GPIO_PIN_1 // PH1
#define LED_TIM             TIM4 // timer propio del LED (APB1, 100 MHz)
#define LED_TIM_IRQ         TIM4_IRQn // linea del NVIC del TIM4
#define LED_TIM_PSC         9999U // el contador avanza cada 0.1 ms
#define LED_TIM_ARR         2499U // 2500 cuentas de 0.1 ms = 250 ms

// ---------------------------------------------------------------- REFRESCO
// 100 MHz / (9999 + 1) = 10 kHz; 10 kHz / (4999 + 1) = 2 Hz -> un tick cada 500 ms
#define REFRESCO_TIM        TIM10 // timer del refresco (APB2, 100 MHz)
#define REFRESCO_TIM_IRQ    TIM1_UP_TIM10_IRQn // vector compartido con el update del TIM1 (no se usa)
#define REFRESCO_TIM_PSC    9999U // el contador avanza cada 0.1 ms
#define REFRESCO_TIM_ARR    4999U // 5000 cuentas de 0.1 ms = 500 ms
#define REFRESCO_TICK_MS    500U // cada cuanto llega un tick, en ms
#define RTC_LEER_TICKS      1U // 1 x 500 ms: leer el DS1307 dos veces por segundo
#define LCD_TICKS           1U // 1 x 500 ms: refrescar la LCD dos veces por segundo
#define SERVO_PASO_TICKS    1U // 1 x 500 ms: un paso del barrido del servo

// ---------------------------------------------------------------- UART
#define UART_INSTANCIA      USART2 // USART2 va al ST-LINK (puerto COM virtual)
#define UART_PUERTO         GPIOA // puerto de PA2 y PA3
#define UART_PIN_TX         GPIO_PIN_2 // PA2 = USART2_TX
#define UART_PIN_RX         GPIO_PIN_3 // PA3 = USART2_RX
#define UART_AF             GPIO_AF7_USART2 // funcion alterna 7
#define UART_BAUDIOS        115200U // velocidad de la terminal
#define UART_IRQ            USART2_IRQn // linea del NVIC de la USART2
#define UART_DMA_STREAM_RX  DMA1_Stream5 // USART2_RX = DMA1 stream 5
#define UART_DMA_CANAL_RX   DMA_CHANNEL_4 // canal 4
#define UART_DMA_RX_IRQ     DMA1_Stream5_IRQn // linea del NVIC del stream 5
#define UART_DMA_STREAM_TX  DMA1_Stream6 // USART2_TX = DMA1 stream 6
#define UART_DMA_CANAL_TX   DMA_CHANNEL_4 // canal 4
#define UART_DMA_TX_IRQ     DMA1_Stream6_IRQn // linea del NVIC del stream 6

// ---------------------------------------------------------------- I2C
#define I2C_INSTANCIA       I2C1 // I2C compartido por el DS1307 y la LCD
#define I2C_PUERTO          GPIOB // puerto de PB8 y PB9
#define I2C_PIN_SCL         GPIO_PIN_8 // PB8 = I2C1_SCL, tolera 5 V (FT)
#define I2C_PIN_SDA         GPIO_PIN_9 // PB9 = I2C1_SDA, tolera 5 V (FT)
#define I2C_AF              GPIO_AF4_I2C1 // funcion alterna 4
#define I2C_VELOCIDAD_HZ    80000U // 80 kHz: entre 88 y 100 kHz el micro tiene una falla conocida
#define I2C_EVENTOS_IRQ     I2C1_EV_IRQn // linea del NVIC de los eventos del I2C1
#define I2C_ERRORES_IRQ     I2C1_ER_IRQn // linea del NVIC de los errores del I2C1
#define I2C_DMA_STREAM_RX   DMA1_Stream0 // I2C1_RX = DMA1 stream 0 (el 5 lo usa la UART)
#define I2C_DMA_CANAL_RX    DMA_CHANNEL_1 // canal 1
#define I2C_DMA_RX_IRQ      DMA1_Stream0_IRQn // linea del NVIC del stream 0
#define I2C_DMA_STREAM_TX   DMA1_Stream7 // I2C1_TX = DMA1 stream 7 (el 6 lo usa la UART)
#define I2C_DMA_CANAL_TX    DMA_CHANNEL_1 // canal 1
#define I2C_DMA_TX_IRQ      DMA1_Stream7_IRQn // linea del NVIC del stream 7

// Direcciones de 7 bits de los esclavos
#define DS1307_DIRECCION    0x68U // 1101000 (DS1307, Slave Receiver Mode)
#define LCD_DIRECCION       0x21U // direccion del PCF8574 de la LCD

// ---------------------------------------------------------------- ADC
#define ADC_INSTANCIA       ADC1 // ADC de los dos ejes del joystick
#define ADC_PUERTO_X        GPIOA // puerto del eje X
#define ADC_PIN_X           GPIO_PIN_4 // PA4 = ADC1_IN4
#define ADC_CANAL_X         ADC_CHANNEL_4 // canal 4 del ADC1
#define ADC_PUERTO_Y        GPIOB // puerto del eje Y
#define ADC_PIN_Y           GPIO_PIN_0 // PB0 = ADC1_IN8
#define ADC_CANAL_Y         ADC_CHANNEL_8 // canal 8 del ADC1
#define ADC_MUESTREO        ADC_SAMPLETIME_56CYCLES // 56 ciclos: aguanta hasta 26.7 kohm (6.3)
#define ADC_LINEA_IRQ       ADC_IRQn // linea del NVIC del ADC (solo para el overrun)
#define ADC_DMA_STREAM      DMA2_Stream0 // ADC1 = DMA2 stream 0
#define ADC_DMA_CANAL       DMA_CHANNEL_0 // canal 0
#define ADC_DMA_IRQ        DMA2_Stream0_IRQn // linea del NVIC del stream 0 del DMA2

// Timer que dispara el ADC por TRGO (sin interrupcion)
// fs = 100 MHz / ((PSC + 1) x (ARR + 1)), con PSC = 0 -> ARR = 100 MHz / fs - 1
#define ADC_TIM             TIM2 // TIM2 de 32 bits (APB1, 100 MHz)
#define ADC_TIM_PSC         0U // sin preescaler, todo se ajusta con el ARR
#define ADC_FS_INICIAL_HZ   50000U // 50 kHz por canal: 17 muestras por periodo a 3 kHz (6.6)
#define ADC_FS_MIN_HZ       1000U // minimo que acepta el comando fs
#define ADC_FS_MAX_HZ       100000U // maximo que acepta el comando fs (el ADC llega a ~180 kHz, 6.4)

// ---------------------------------------------------------------- BOTON DEL JOYSTICK
#define BOTON_PUERTO         GPIOC // puerto del boton
#define BOTON_PIN            GPIO_PIN_10 // PC10 = SW del joystick
#define BOTON_IRQ            EXTI15_10_IRQn // las lineas 10 a 15 comparten la interrupcion
#define BOTON_ANTIRREBOTE_MS 50U // el boton debe estar suelto este tiempo antes de otra presion

// ---------------------------------------------------------------- SERVO
// 100 MHz / (99 + 1) = 1 MHz (1 us por cuenta); 1 MHz / (19999 + 1) = 50 Hz
#define SERVO_TIM           TIM3 // timer del PWM (APB1, 100 MHz)
#define SERVO_CANAL         TIM_CHANNEL_1 // canal 1 = PA6
#define SERVO_PUERTO        GPIOA // puerto del pin del servo
#define SERVO_PIN           GPIO_PIN_6 // PA6 = TIM3_CH1
#define SERVO_AF            GPIO_AF2_TIM3 // funcion alterna 2
#define SERVO_TIM_PSC       99U // el contador avanza cada 1 us
#define SERVO_TIM_ARR       19999U // 20000 us = 20 ms = 50 Hz

#endif // _CONFIG_H_
