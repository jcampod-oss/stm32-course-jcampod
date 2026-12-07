// callbacks.c
// Todos los callbacks de la HAL del proyecto
// Cada callback revisa que periferico fue y solo levanta una bandera o llama una funcion corta
// Autor: Juan Pablo Campo Dorian

#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "callbacks.h"
#include "led_estado.h"
#include "uart.h"
#include "adc.h"

// Banderas de la maquina de estados (las lee y las limpia get_next_event en main.c)
volatile uint8_t uart_rx_flag = 0U; // se lleno un bloque de recepcion
volatile uint8_t i2c_fin_flag = 0U; // termino una transferencia I2C
volatile uint8_t i2c_falla_flag = 0U; // el I2C aviso un error
volatile uint8_t adc_lleno_flag = 0U; // el DMA del ADC lleno el buffer (o hubo overrun)
volatile uint8_t rtc_leer_flag = 0U; // toca leer el RTC
volatile uint8_t lcd_flag = 0U; // toca refrescar la LCD
volatile uint8_t servo_paso_flag = 0U; // toca un paso del barrido
volatile uint8_t boton_flag = 0U; // cambio el pin del boton del joystick

// Funciones privadas
static void refresco_contar(void);

// ---------------------------------------------------------------- TIMERS
// Callback cuando un timer llega a su ARR (sirve para TODOS los timers con interrupcion)
// TIM2 (disparo del ADC) y TIM3 (servo) no tienen interrupcion: nunca llegan aqui
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == LED_TIM) {
        led_estado_isr_cambiar(); // unica excepcion: el LED cambia aqui mismo
    } else if (htim->Instance == REFRESCO_TIM) {
        refresco_contar(); // contando ticks para levantar banderas
    } else {
        // otro timer: no hace nada
    }
}

// Contando ticks del refresco (cada 500 ms), como el contador_blinky de la tarea 2
static void refresco_contar(void)
{
    static uint32_t ticks_rtc = 0U; // ticks desde la ultima lectura del RTC
    static uint32_t ticks_lcd = 0U; // ticks desde el ultimo refresco de la LCD
    static uint32_t ticks_servo = 0U; // ticks desde el ultimo paso del servo

    ticks_rtc++;
    if (ticks_rtc >= RTC_LEER_TICKS) {
        ticks_rtc = 0U;
        rtc_leer_flag = 1U; // toca leer el RTC
    }
    ticks_lcd++;
    if (ticks_lcd >= LCD_TICKS) {
        ticks_lcd = 0U;
        lcd_flag = 1U; // toca refrescar la LCD
    }
    ticks_servo++;
    if (ticks_servo >= SERVO_PASO_TICKS) {
        ticks_servo = 0U;
        servo_paso_flag = 1U; // toca un paso del barrido
    }
}

// ---------------------------------------------------------------- UART
// Callback cuando un bloque de recepcion termina (linea quieta IDLE o bloque lleno)
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance != UART_INSTANCIA) {
        return; // si no es la USART2 no hacemos nada
    }
    if (HAL_UARTEx_GetRxEventType(huart) == HAL_UART_RXEVENT_HT) {
        return; // aviso de mitad: esta apagado, pero por si acaso no es un bloque
    }
    uart_isr_bloque_recibido(Size); // el modulo guarda el tamano y pasa al otro bloque
    uart_rx_flag = 1U; // avisando a la maquina de estados
}

// Callback cuando sale el ultimo byte por DMA
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == UART_INSTANCIA) {
        uart_isr_tx_terminado(); // el DMA de TX queda libre
    }
}

// Callback de error de la UART (ruido, overrun...): el modulo vuelve a arrancar la recepcion
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == UART_INSTANCIA) {
        uart_isr_error(); // rearmando la recepcion
    }
}

// ---------------------------------------------------------------- I2C
// Callback cuando termina una lectura de registros (DS1307)
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C_INSTANCIA) {
        i2c_fin_flag = 1U; // el main sabe quien era el dueno del bus
    }
}

// Callback cuando termina una escritura de registros (DS1307)
void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C_INSTANCIA) {
        i2c_fin_flag = 1U;
    }
}

// Callback cuando termina un envio simple (LCD por el PCF8574)
void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C_INSTANCIA) {
        i2c_fin_flag = 1U;
    }
}

// Callback de error del I2C (por ejemplo NACK si el modulo no responde)
void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    if (hi2c->Instance == I2C_INSTANCIA) {
        i2c_falla_flag = 1U; // el main avisa y libera el bus
    }
}

// ---------------------------------------------------------------- ADC
// Callback cuando el DMA del ADC lleno todo el buffer (1024 datos = 512 de X y 512 de Y)
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC_INSTANCIA) {
        adc_lleno_flag = 1U; // el main separa los dos canales
    }
}

// Callback de error del ADC (overrun: un dato se perdio) o de su DMA
void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC_INSTANCIA) {
        adc_isr_error(); // el modulo anota que esta captura no sirve
        adc_lleno_flag = 1U; // el main la descarta y arranca otra
    }
}

// ---------------------------------------------------------------- BOTON
// Callback cuando cambia un pin con interrupcion externa
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == BOTON_PIN) {
        boton_flag = 1U; // el main revisa si fue una presion de verdad
    }
}
