/*
 * ============================================================================
 *  main.c
 * ============================================================================
 *  Proyecto : Examen final Taller V - 2026-S2
 *  Materia  : Taller 5, Universidad Nacional de Colombia
 *  Autor    : Juan Pablo Campo Dorian (jcampod@unal.edu.co)
 *  Fecha    : diciembre de 2026
 *  Placa    : NUCLEO-F411RE (STM32F411RE, Cortex-M4) + tarjeta de expansion del curso
 *  Reloj    : HSI 16 MHz -> PLL (M = 8, N = 100, P = 2) -> SYSCLK 100 MHz
 *             AHB 100 MHz, APB1 50 MHz, APB2 100 MHz, todos los timers a 100 MHz
 *  Herram.  : VS Code + extension STM32, CMake, arm-none-eabi-gcc, HAL de ST (sin CubeMX)
 *
 *  ---------------------------------------------------------------------------
 *  De que se trata
 *  ---------------------------------------------------------------------------
 *  El micro corre a 100 MHz y saca por PA8 (MCO1) una de sus senales internas
 *  (HSI, LSE o PLL) dividida de 1 a 5, para verla en el osciloscopio. Un LED en
 *  PH1 cambia cada 250 ms con su propio timer (TIM4), sin importar lo que haga
 *  el resto del programa. Desde CoolTerm le mandamos comandos por la USART2 (que
 *  recibe y transmite por DMA, para: cambiar el MCO1, poner
 *  y leer la hora del RTC externo DS1307, cambiar la frecuencia de muestreo del
 *  ADC y pedir los 512 datos de cada eje del joystick, y mover el servomotor.
 *  El ADC lee los dos ejes del joystick (o el generador de senales) disparado
 *  por el TIM2 sin interrupcion (EXTEN/EXTSEL). El DS1307 y la LCD 20x4
 *  comparten el I2C1, siempre por DMA. La LCD tiene tres pantallas (la hora,
 *  el servo y el joystick) y se cambia con el boton del joystick.
 *
 *  ---------------------------------------------------------------------------
 *  Comandos (CoolTerm, 115200 baudios, 8N1, por el USB del ST-LINK)
 *  ---------------------------------------------------------------------------
 *    help                    lista los comandos
 *    mco                     muestra fuente, preescaler y frecuencia del MCO1
 *    mco src <hsi|lse|pll>   cambia la fuente del MCO1
 *    mco div <1..5>          cambia el preescaler del MCO1
 *    settime <hh> <mm> <ss>  pone la hora del DS1307 (24 h)
 *    setdate <dd> <mm> <aa>  pone la fecha del DS1307 (anio 20aa)
 *    gettime                 lee la hora del DS1307
 *    getdate                 lee la fecha del DS1307
 *    fs [<hz>]               muestra o cambia la frecuencia de muestreo (1000 a 100000 Hz)
 *    adc                     captura 512 datos de X y de Y y los manda en dos columnas
 *    servo [<0..180>]        muestra o mueve el servo a un angulo
 *    sweep <on|off>          arranca o para el barrido del servo
 *
 *  ---------------------------------------------------------------------------
 *  Hardware y pines
 *  ---------------------------------------------------------------------------
 *    Pin   Funcion                 Periferico                 Conexion
 *    PA2   USART2_TX (AF7)         USART2 + DMA1 stream 6     ST-LINK por dentro
 *    PA3   USART2_RX (AF7)         USART2 + DMA1 stream 5     ST-LINK por dentro
 *    PA8   MCO1 (AF0)              RCC                        punta del osciloscopio
 *    PH1   salida digital          TIM4 (interrupcion 250 ms) LED de estado de la tarjeta
 *    PA4   ADC1_IN4 (analogico)    ADC1 + DMA2 stream 0       1 kohm -> eje X del joystick
 *    PB0   ADC1_IN8 (analogico)    ADC1, disparo TIM2_TRGO    1 kohm -> eje Y del joystick
 *    PA6   TIM3_CH1 (AF2)          TIM3, PWM 50 Hz            cable naranja del servo
 *    PB8   I2C1_SCL (AF4, OD)      I2C1 + DMA1 stream 0 y 7   SCL del DS1307 y de la LCD
 *    PB9   I2C1_SDA (AF4, OD)      I2C1, 80 kHz               SDA del DS1307 y de la LCD
 *    PC10  entrada con pull up     EXTI10 (interrupcion)      boton del joystick (SW)
 *    (sin pin)                     TIM10 (interrupcion 500 ms) banderas de RTC, LCD y servo
 *    Joystick a 3.3 V. DS1307 y LCD a 5 V (pull ups de los modulos). Servo con fuente
 *    de 5 V aparte y GND comun. Montaje completo en materiales_y_montaje.md.
 *
 *  ---------------------------------------------------------------------------
 *  Maquina de estados
 *  ---------------------------------------------------------------------------
 *  Las interrupciones solo levantan banderas (callbacks.c). En el while(1),
 *  STATE_NULL llama a get_next_event(), que revisa las banderas en este orden:
 *    I2C_FALLA -> COMANDO -> UART_RX -> I2C_FIN -> ADC_LLENO -> UART_TX ->
 *    ADC_ENVIAR -> BOTON -> RTC_LEER -> LCD -> SERVO_PASO
 *  Cada evento lleva a un estado que hace una sola cosa y vuelve a STATE_NULL.
 *  El LED de estado no pasa por la maquina: lo cambia su propio timer.
 *  Diagrama completo en diagrama_estados.md.
 *
 *  ---------------------------------------------------------------------------
 *  Archivos del proyecto
 *  ---------------------------------------------------------------------------
 *    Core/Src/main.c          este archivo: arranque y maquina de estados
 *    Core/Src/callbacks.c     todos los callbacks de la HAL (solo levantan banderas)
 *    Core/Inc/config.h        pines, timers, DMA y prioridades
 *    Core/Src/system.c        reloj a 100 MHz, LSE y Error_Handler
 *    Core/Src/mco.c           MCO1 en PA8
 *    Core/Src/led_estado.c    LED de estado con TIM4
 *    Core/Src/refresco.c      TIM10, tick de 500 ms
 *    Core/Src/uart.c          USART2 + DMA ping-pong + armado de lineas
 *    Core/Src/cmd_parser.c    parte la linea en comando y argumentos
 *    Core/Src/commands.c      lo que hace cada comando
 *    Core/Src/i2c_bus.c       I2C1 + DMA con un solo dueno del bus
 *    Core/Src/ds1307.c        RTC externo DS1307
 *    Core/Src/lcd.c           LCD 20x4 con PCF8574
 *    Core/Src/boton.c         boton del joystick en PC10
 *    Core/Src/adc.c           ADC1 + TIM2 + DMA2, adc_x[512] y adc_y[512]
 *    Core/Src/servo.c         PWM del servo con TIM3
 *    Core/Src/stm32f4xx_it.c  solo el SysTick
 * ============================================================================
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "callbacks.h"
#include "system.h"
#include "mco.h"
#include "led_estado.h"
#include "refresco.h"
#include "uart.h"
#include "cmd_parser.h"
#include "commands.h"
#include "i2c_bus.h"
#include "ds1307.h"
#include "lcd.h"
#include "boton.h"
#include "adc.h"
#include "servo.h"

// Constantes
#define LINEA_TAMANO      64U // caracteres de una linea de comando, con el '\0'
#define RESPUESTA_TAMANO  1100U // tamano de la respuesta de un comando (help es la mas larga)
#define AVISO_TAMANO      96U // mensajes cortos (errores del I2C, bienvenida)

// MAQUINA DE ESTADOS FINITOS (FSM)
// Estados
typedef enum {
    STATE_NULL,          // reposo, espera un evento
    STATE_I2C_FALLA,     // avisa un error del I2C y libera el bus
    STATE_COMANDO,       // parte la linea, ejecuta el comando y deja la respuesta
    STATE_UART_RX,       // pasa los bytes de los bloques A/B a la linea
    STATE_I2C_FIN,       // termino una transferencia I2C: guarda y libera el bus
    STATE_ADC_SEPARAR,   // separa el buffer intercalado en adc_x y adc_y
    STATE_UART_TX,       // arranca el DMA de transmision con el texto pendiente
    STATE_ADC_ENVIAR,    // manda unas lineas del volcado del ADC
    STATE_RTC_LEER,      // pide la hora al DS1307 por DMA
    STATE_LCD,           // manda la pantalla que toca a la LCD por DMA
    STATE_SERVO_PASO,    // da un paso del barrido del servo
    STATE_BOTON,         // cambia la pantalla de la LCD si fue una presion de verdad
    STATE_ERROR,         // lleva la maquina a STATE_NULL si algo se salio del rango
    NUM_STATE            // CENTINELA: avisa que se salio del rango
} state_t;

// Eventos (el orden de prioridad esta en get_next_event)
typedef enum {
    EV_NULL,             // no hay ningun evento
    EV_I2C_FALLA,        // el I2C aviso un error (o no arranco, o se demoro demasiado)
    EV_COMANDO,          // llego un Enter, hay una linea lista
    EV_UART_RX,          // hay un bloque de recepcion con bytes sin leer
    EV_I2C_FIN,          // termino el DMA del I2C
    EV_ADC_LLENO,        // el DMA del ADC lleno las 2 x 512 muestras
    EV_UART_TX,          // hay texto esperando y el DMA de TX esta libre
    EV_ADC_ENVIAR,       // hay un volcado del ADC en curso y la UART esta vacia
    EV_RTC_LEER,         // toca leer el RTC y el bus esta libre
    EV_LCD,              // toca refrescar la LCD y el bus esta libre
    EV_SERVO_PASO,       // toca un paso del barrido del servo
    EV_BOTON,            // cambio el pin del boton del joystick
    NUM_EVENTS           // CENTINELA: avisa que se salio del rango
} evento_t;

// Variables
static state_t estado_actual = STATE_NULL; // empezar en el estado de reposo
static uint8_t state_entry_flag = 1U; // vale 1 al llegar a un estado para que su accion corra una sola vez
static char    respuesta[RESPUESTA_TAMANO]; // respuesta del comando

// Funciones privadas
static evento_t get_next_event(void);
static state_t  estado_del_evento(evento_t evento);
static void     comando_atender(void);
static void     i2c_atender_fin(void);
static void     i2c_atender_falla(void);
static void     mostrar_arranque(void);
static void     boton_atender(void);

// Iniciando el programa principal
int main(void)
{
    evento_t evento_actual = EV_NULL; // comienza sin eventos

    HAL_Init(); // iniciando la HAL
    SystemClock_Config(); // reloj a 100 MHz con el PLL
    mco_init(); // MCO1 activo desde el arranque (PLL / 4)
    led_estado_init(); // LED de estado con su timer propio
    uart_init(); // USART2 + DMA
    i2c_bus_init(); // I2C1 + DMA
    ds1307_init(); // RTC externo (si estaba detenido lo arranca)
    lcd_init(); // LCD 20x4 (aqui se permite HAL_Delay, antes del while)
    adc_init(); // ADC1 + TIM2 de disparo + DMA2
    servo_init(); // PWM de 50 Hz, servo en 90 grados
    boton_init(); // boton del joystick con interrupcion
    refresco_init(); // tick de 500 ms, va de ultimo para que todo este listo
    mostrar_arranque(); // mensaje de bienvenida con el estado de cada modulo

    while (1) {
        if (estado_actual == STATE_NULL) {
            evento_actual = get_next_event(); // solo el estado de reposo consulta eventos
        } else {
            evento_actual = EV_NULL;
        }

        // Validando que el estado y el evento esten en rango antes de usarlos
        if ((estado_actual >= NUM_STATE) || (evento_actual >= NUM_EVENTS)) {
            estado_actual = STATE_ERROR;
            state_entry_flag = 1U;
        }

        switch (estado_actual) {
            case STATE_NULL: // estado de reposo
                if (state_entry_flag == 1U) {
                    state_entry_flag = 0U;
                }
                // TRANSICIONES
                if (evento_actual != EV_NULL) {
                    estado_actual = estado_del_evento(evento_actual); // cada evento tiene su estado
                    state_entry_flag = 1U;
                }
                break;

            case STATE_I2C_FALLA:
                if (state_entry_flag == 1U) {
                    i2c_atender_falla(); // avisando por la UART y liberando el bus
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL; // transicion incondicional
                state_entry_flag = 1U;
                break;

            case STATE_COMANDO:
                if (state_entry_flag == 1U) {
                    comando_atender(); // atiende el comando y deja la respuesta en la cola de la UART
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL;
                state_entry_flag = 1U;
                break;

            case STATE_UART_RX:
                if (state_entry_flag == 1U) {
                    uart_procesar_bloques(); // bytes de los bloques A/B -> linea
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL;
                state_entry_flag = 1U;
                break;

            case STATE_I2C_FIN:
                if (state_entry_flag == 1U) {
                    i2c_atender_fin(); // guardando lo leido y liberando el bus
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL;
                state_entry_flag = 1U;
                break;

            case STATE_ADC_SEPARAR:
                if (state_entry_flag == 1U) {
                    adc_separar_canales(); // buffer intercalado -> adc_x y adc_y
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL;
                state_entry_flag = 1U;
                break;

            case STATE_UART_TX:
                if (state_entry_flag == 1U) {
                    uart_enviar_pendiente(); // arrancando el DMA de transmision
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL;
                state_entry_flag = 1U;
                break;

            case STATE_ADC_ENVIAR:
                if (state_entry_flag == 1U) {
                    adc_enviar_trozo(); // unas lineas del volcado
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL;
                state_entry_flag = 1U;
                break;

            case STATE_RTC_LEER:
                if (state_entry_flag == 1U) {
                    (void)ds1307_pedir_lectura(); // si el bus se ocupo, se intenta en el siguiente tick
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL;
                state_entry_flag = 1U;
                break;

            case STATE_LCD:
                if (state_entry_flag == 1U) {
                    (void)lcd_actualizar(); // si el bus se ocupo, se intenta en el siguiente tick
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL;
                state_entry_flag = 1U;
                break;

            case STATE_SERVO_PASO:
                if (state_entry_flag == 1U) {
                    servo_paso_barrido(); // no hace nada si no hay barrido activo
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL;
                state_entry_flag = 1U;
                break;

            case STATE_BOTON:
                if (state_entry_flag == 1U) {
                    boton_atender(); // cambiando la pantalla de la LCD
                    state_entry_flag = 0U;
                }
                estado_actual = STATE_NULL;
                state_entry_flag = 1U;
                break;

            case STATE_ERROR:
            default:
                estado_actual = STATE_NULL; // vuelve al reposo sin hacer nada
                state_entry_flag = 1U;
                break;
        }
    }
}

// Convirtiendo las banderas en un evento, en orden de prioridad
// Lee la bandera, la limpia y devuelve el evento. Si nada esta listo devuelve EV_NULL
static evento_t get_next_event(void)
{
    if ((i2c_falla_flag == 1U) || (i2c_bus_falla_detectada() == true)) {
        i2c_falla_flag = 0U; // la falla sin callback se limpia sola en i2c_bus_cerrar_falla()
        return EV_I2C_FALLA;
    }
    if (uart_linea_lista() == true) {
        return EV_COMANDO; // se limpia sola cuando comando_atender() toma la linea
    }
    if ((uart_rx_flag == 1U) || (uart_hay_bloque_listo() == true)) {
        uart_rx_flag = 0U; // el bloque se suelta solo cuando se termina de leer
        return EV_UART_RX;
    }
    if (i2c_fin_flag == 1U) {
        i2c_fin_flag = 0U;
        return EV_I2C_FIN;
    }
    if (adc_lleno_flag == 1U) {
        adc_lleno_flag = 0U;
        return EV_ADC_LLENO;
    }
    if ((uart_hay_pendiente() == true) && (uart_tx_libre() == true)) {
        return EV_UART_TX; // se limpia sola cuando arranca el DMA
    }
    if ((adc_volcado_activo() == true) && (uart_hay_pendiente() == false)) {
        return EV_ADC_ENVIAR; // se termina sola cuando se mandan las 512 lineas
    }
    if (boton_flag == 1U) {
        boton_flag = 0U;
        return EV_BOTON;
    }
    if ((rtc_leer_flag == 1U) && (i2c_bus_libre() == true)) {
        rtc_leer_flag = 0U; // solo se limpia si de verdad se puede atender
        return EV_RTC_LEER;
    }
    if ((lcd_flag == 1U) && (i2c_bus_libre() == true)) {
        lcd_flag = 0U; // si el bus esta ocupado la bandera espera su turno
        return EV_LCD;
    }
    if (servo_paso_flag == 1U) {
        servo_paso_flag = 0U;
        return EV_SERVO_PASO;
    }
    return EV_NULL;
}

// Traduciendo el evento al estado que lo atiende 
static state_t estado_del_evento(evento_t evento)
{
    switch (evento) {
        case EV_I2C_FALLA:  return STATE_I2C_FALLA;
        case EV_COMANDO:    return STATE_COMANDO;
        case EV_UART_RX:    return STATE_UART_RX;
        case EV_I2C_FIN:    return STATE_I2C_FIN;
        case EV_ADC_LLENO:  return STATE_ADC_SEPARAR;
        case EV_UART_TX:    return STATE_UART_TX;
        case EV_ADC_ENVIAR: return STATE_ADC_ENVIAR;
        case EV_RTC_LEER:   return STATE_RTC_LEER;
        case EV_LCD:        return STATE_LCD;
        case EV_SERVO_PASO: return STATE_SERVO_PASO;
        case EV_BOTON:      return STATE_BOTON;
        default:            return STATE_ERROR;
    }
}

// Atendiendo la linea que llego: partir, ejecutar y responder
static void comando_atender(void)
{
    char linea[LINEA_TAMANO]; // copia de la linea escrita
    cmd_t cmd; // comando partido

    if (uart_tomar_linea(linea, sizeof linea) == false) {
        uart_enviar_texto("error: line too long\r\n> "); // la linea no cabia
        return;
    }
    if (cmd_parse(linea, &cmd) == true) {
        commands_execute(&cmd, respuesta, sizeof respuesta); // ejecutando el comando
        uart_enviar_texto(respuesta); // dejando la respuesta para que salga por DMA
        uart_enviar_texto("\r\n"); // bajando de linea
    }
    uart_enviar_texto("> "); // mostrando el prompt
}

// Cambiando la pantalla de la LCD cuando se presiona el boton
static void boton_atender(void)
{
    if (boton_presion_valida() == true) {
        lcd_siguiente_pantalla(); // pasando a la siguiente pantalla
        lcd_flag = 1U; // refrescando la LCD de una vez, sin esperar el tick
    }
}

// Terminando una transferencia I2C segun quien la pidio
static void i2c_atender_fin(void)
{
    i2c_dueno_t dueno = i2c_bus_dueno(); // quien estaba usando el bus

    if (dueno == I2C_DUENO_RTC_LEER) {
        ds1307_guardar_lectura(); // BCD -> decimal
    } else if (dueno == I2C_DUENO_LCD) {
        lcd_transferencia_terminada(); // la pantalla ya salio
    } else {
        // escritura del RTC: no hay nada que guardar, la siguiente lectura muestra la hora nueva
    }
    i2c_bus_liberar(); // el bus queda libre para el siguiente
}

// Avisando un error del I2C y liberando el bus
static void i2c_atender_falla(void)
{
    char texto[AVISO_TAMANO]; // aviso que se manda
    i2c_dueno_t dueno = i2c_bus_dueno(); // quien estaba usando el bus

    i2c_fin_flag = 0U; // si tambien llego un aviso de fin, ya no sirve
    i2c_bus_cerrar_falla(); // guarda el error, reinicia el I2C1 y libera el bus

    if (dueno == I2C_DUENO_NINGUNO) {
        return; // aviso viejo sin transferencia: no hay nada que contar
    }
    if (dueno == I2C_DUENO_RTC_LEER) {
        ds1307_marcar_sin_datos(); // la hora guardada ya no es confiable
    } else if (dueno == I2C_DUENO_LCD) {
        lcd_transferencia_terminada(); // el buffer de la LCD queda libre
    } else {
        // fallo la escritura del RTC: el aviso de abajo basta
    }

    if (i2c_bus_fallas_seguidas(dueno) == 1U) {
        (void)snprintf(texto, sizeof texto, "\r\nerror: i2c %s failed (hal code 0x%02lX), check wiring\r\n> ",
                       i2c_bus_nombre_dueno(dueno), (unsigned long)i2c_bus_ultimo_error()); // armando el aviso
        uart_enviar_texto(texto); // dejando el aviso para que salga por DMA
    }
}

// Mandando el mensaje de bienvenida con el estado de cada modulo
static void mostrar_arranque(void)
{
    char texto[AVISO_TAMANO]; // linea que se arma

    uart_enviar_texto("\r\n\r\n=== Examen Taller V 2026-S2, NUCLEO-F411RE ===\r\n");
    (void)snprintf(texto, sizeof texto, "sysclk %lu Hz, mco1 (PA8) = %s / %lu = %lu Hz\r\n",
                   (unsigned long)HAL_RCC_GetSysClockFreq(), mco_nombre_fuente(mco_get_fuente()),
                   (unsigned long)mco_get_divisor(), (unsigned long)mco_get_frecuencia_hz());
    uart_enviar_texto(texto);

    if (system_lse_lista() == true) {
        uart_enviar_texto("lse 32.768 kHz: ready\r\n");
    } else {
        uart_enviar_texto("lse 32.768 kHz: NOT ready (mco src lse will be refused)\r\n");
    }
    if (ds1307_datos_validos() == true) {
        uart_enviar_texto("rtc ds1307 (0x68): ok\r\n");
    } else {
        uart_enviar_texto("rtc ds1307 (0x68): NOT found, check wiring\r\n");
    }
    if (lcd_presente() == true) {
        (void)snprintf(texto, sizeof texto, "lcd pcf8574 (0x%02lX): ok\r\n", (unsigned long)LCD_DIRECCION);
    } else {
        (void)snprintf(texto, sizeof texto, "lcd pcf8574 (0x%02lX): NOT found (wiring or LCD_DIRECCION)\r\n",
                       (unsigned long)LCD_DIRECCION);
    }
    uart_enviar_texto(texto);
    (void)snprintf(texto, sizeof texto, "adc fs = %lu Hz per channel, servo = %lu deg\r\nType help\r\n> ",
                   (unsigned long)adc_get_frecuencia(), (unsigned long)servo_get_angulo());
    uart_enviar_texto(texto);
}
