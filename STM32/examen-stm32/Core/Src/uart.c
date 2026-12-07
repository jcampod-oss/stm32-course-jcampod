// uart.c
// USART2 con DMA: recibe en dos bloques (A y B) y transmite por DMA
// Cuando un bloque se llena o la linea se queda quieta, la HAL llama a callbacks.c
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "system.h"
#include "uart.h"

// Constantes privadas
#define RX_TAMANO_BLOQUE   32U // bytes de cada bloque de recepcion (A y B)
#define TX_TAMANO          1200U // texto que puede esperar para salir
#define LINEA_MAX          63U // caracteres que caben en una linea de comando
#define TEXTO_MAX          TX_TAMANO // limite fijo para medir un texto
#define BYTE_BORRAR        0x08U // tecla backspace
#define BYTE_SUPRIMIR      0x7FU // algunas terminales mandan DEL al borrar

static UART_HandleTypeDef huart2; // handle de la UART
static DMA_HandleTypeDef  hdma_uart_rx; // handle del DMA de recepcion
static DMA_HandleTypeDef  hdma_uart_tx; // handle del DMA de transmision

// Recepcion ping-pong (indice 0 = bloque A, indice 1 = bloque B)
static uint8_t           rx_bloque[2][RX_TAMANO_BLOQUE]; // los dos bloques
static volatile uint16_t rx_cantidad[2]; // cuantos bytes llegaron a cada bloque
static volatile uint8_t  rx_listo[2]; // 0 = del DMA, 1 = del main
static volatile uint8_t  rx_indice_dma = 0U; // bloque que esta llenando el DMA
static volatile uint8_t  rx_pausada = 0U; // 1 si los dos bloques estaban ocupados
static uint8_t           rx_indice_lectura = 0U; // bloque que toca leer (solo el main)
static uint16_t          rx_posicion = 0U; // siguiente byte a leer dentro de ese bloque

// Linea que se esta escribiendo (+1 para el '\0')
static char    linea[LINEA_MAX + 1U]; // caracteres de la linea
static uint16_t linea_largo = 0U; // cuantos caracteres lleva
static bool    linea_muy_larga = false; // se paso de LINEA_MAX
static bool    linea_lista = false; // llego el Enter y el main no la ha tomado
static uint8_t byte_anterior = 0U; // para no contar dos veces un \r\n

static uint8_t          tx_espera[TX_TAMANO]; // texto esperando para salir
static uint16_t         tx_espera_largo = 0U; // cuantos bytes hay esperando
static uint8_t          tx_dma[TX_TAMANO]; // texto que esta mandando el DMA
static volatile uint8_t tx_ocupado = 0U; // 1 desde que arranca el DMA hasta que termina la interrupcion

// Funciones privadas
static void uart_dma_init(void);
static void uart_arrancar_rx(void);
static void uart_soltar_bloque(void);
static void uart_enviar_bytes(const uint8_t *datos, uint16_t cantidad);
static void linea_agregar_byte(uint8_t nuevo);

// Configurando la USART2
void uart_init(void)
{
    GPIO_InitTypeDef gpio = {0}; // configuracion de los pines, empieza en ceros

    // 1. Activando la senal de reloj
    __HAL_RCC_USART2_CLK_ENABLE(); // reloj para la USART2
    __HAL_RCC_GPIOA_CLK_ENABLE(); // reloj para el GPIOA
    __HAL_RCC_DMA1_CLK_ENABLE(); // reloj para el DMA1

    // 2. Configurando PA2 y PA3 en AF7
    gpio.Pin       = UART_PIN_TX | UART_PIN_RX; // pines PA2 y PA3
    gpio.Mode      = GPIO_MODE_AF_PP; // funcion alterna push pull
    gpio.Pull      = GPIO_PULLUP; // pull up, la UART en reposo esta en 1
    gpio.Speed     = GPIO_SPEED_FREQ_LOW; // velocidad baja
    gpio.Alternate = UART_AF; // funcion alterna 7
    HAL_GPIO_Init(UART_PUERTO, &gpio); // aplicando la configuracion

    // 3. Llenando el handle de la UART
    huart2.Instance          = UART_INSTANCIA; // usando la USART2
    huart2.Init.BaudRate     = UART_BAUDIOS; // 115200 baudios
    huart2.Init.WordLength   = UART_WORDLENGTH_8B; // 8 bits de datos
    huart2.Init.StopBits     = UART_STOPBITS_1; // 1 bit de parada
    huart2.Init.Parity       = UART_PARITY_NONE; // sin paridad
    huart2.Init.Mode         = UART_MODE_TX_RX; // manda y recibe
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE; // sin control de flujo
    huart2.Init.OverSampling = UART_OVERSAMPLING_16; // sobremuestreo de 16

    // 4. Aplicando la configuracion
    if (HAL_UART_Init(&huart2) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }

    // 5. Configurando los dos DMA
    uart_dma_init();

    // 6. Habilitando las interrupciones: los dos streams y la USART2 (IDLE, errores y fin de TX)
    HAL_NVIC_SetPriority(UART_DMA_RX_IRQ, PRIO_UART, 0U); // prioridad del stream 5
    HAL_NVIC_EnableIRQ(UART_DMA_RX_IRQ); // habilitando la linea del NVIC
    HAL_NVIC_SetPriority(UART_DMA_TX_IRQ, PRIO_UART, 0U); // prioridad del stream 6
    HAL_NVIC_EnableIRQ(UART_DMA_TX_IRQ); // habilitando la linea del NVIC
    HAL_NVIC_SetPriority(UART_IRQ, PRIO_UART, 0U); // prioridad de la USART2
    HAL_NVIC_EnableIRQ(UART_IRQ); // habilitando la linea del NVIC

    // 7. Arrancando la recepcion en el bloque A
    rx_listo[0]       = 0U; // el bloque A es del DMA
    rx_listo[1]       = 0U; // el bloque B es del DMA
    rx_indice_dma     = 0U; // el DMA empieza en el bloque A
    rx_indice_lectura = 0U; // el main lee primero el bloque A
    rx_posicion       = 0U; // desde el primer byte
    uart_arrancar_rx(); // arrancando la recepcion
}

// Lo que hace la interrupcion cuando un bloque termina: guardar el tamano y pasar al otro bloque
void uart_isr_bloque_recibido(uint16_t cantidad)
{
    uint8_t otro = 0U; // el otro bloque

    rx_cantidad[rx_indice_dma] = cantidad; // guardando cuantos bytes llegaron
    rx_listo[rx_indice_dma]    = 1U; // ahora el bloque es del main

    if (rx_indice_dma == 0U) {
        otro = 1U; // estaba en A, sigue en B
    } else {
        otro = 0U; // estaba en B, sigue en A
    }

    if (rx_listo[otro] == 0U) {
        rx_indice_dma = otro; // el DMA pasa al otro bloque
        uart_arrancar_rx(); // arrancando la recepcion en el otro bloque
    } else {
        rx_pausada = 1U; // no hay bloque libre
    }
}

// Lo que hace la interrupcion cuando sale el ultimo byte por DMA
void uart_isr_tx_terminado(void)
{
    tx_ocupado = 0U; // el DMA de TX queda libre
}

// Lo que hace la interrupcion si hubo un error
void uart_isr_error(void)
{
    if (huart2.gState == HAL_UART_STATE_READY) {
        tx_ocupado = 0U; // un error de transmision tambien termina aqui
    }
    if (rx_pausada == 0U) {
        uart_arrancar_rx(); // la pausa solo la quita el main
    }
}

// Revisando si hay un bloque con bytes sin procesar
bool uart_hay_bloque_listo(void)
{
    if (rx_listo[rx_indice_lectura] == 1U) {
        return true;
    }
    return false;
}

// Pasando los bytes de los bloques listos a la linea
// Si en la mitad de un bloque llega un Enter, se para ahi: primero se atiende ese comando
// y los bytes que faltan se leen en la siguiente vuelta (rx_posicion recuerda donde ibamos)
void uart_procesar_bloques(void)
{
    uint16_t cantidad = 0U; // bytes del bloque que se esta leyendo
    uint8_t vuelta = 0U; // leen los dos bloques

    for (vuelta = 0U; vuelta < 2U; vuelta++) {
        if (rx_listo[rx_indice_lectura] == 0U) {
            return; // no hay mas bloques listos
        }

        cantidad = rx_cantidad[rx_indice_lectura]; // copiando el tamano del bloque
        while ((rx_posicion < cantidad) && (rx_posicion < RX_TAMANO_BLOQUE) && (linea_lista == false)) {
            linea_agregar_byte(rx_bloque[rx_indice_lectura][rx_posicion]); // agregando cada byte a la linea
            rx_posicion++;
        }

        if ((linea_lista == true) && (rx_posicion < cantidad)) {
            return; // quedan bytes en este bloque: se leen despues de atender el comando
        }

        uart_soltar_bloque(); // el bloque ya se leyo completo, vuelve a ser del DMA

        if (linea_lista == true) {
            return; // primero se atiende el comando que llego
        }
    }
}

// Revisando si llego un Enter
bool uart_linea_lista(void)
{
    return linea_lista;
}

// Copiando la linea que llego y dejando lista una linea nueva
bool uart_tomar_linea(char *destino, uint16_t tamano)
{
    bool resultado = true; // si la linea se pudo copiar

    if ((linea_muy_larga == true) || (tamano <= linea_largo)) {
        resultado = false; // no cabe
        destino[0] = '\0'; // dejando el destino vacio
    } else {
        (void)memcpy(destino, linea, linea_largo); // copiando los caracteres
        destino[linea_largo] = '\0'; // terminando el texto
    }

    // Siempre empezamos una linea nueva
    linea_largo     = 0U; // largo en cero
    linea_muy_larga = false; // bajando el aviso
    linea_lista     = false; // la linea ya se tomo
    return resultado;
}

// Copiando un texto que termina en '\0'
void uart_enviar_texto(const char *texto)
{
    uint16_t largo = 0U; // largo del texto

    while ((texto[largo] != '\0') && (largo < TEXTO_MAX)) {
        largo++; // contando caracteres
    }
    uart_enviar_bytes((const uint8_t *)texto, largo); // copiando el texto
}

// Revisando si hay texto esperando para salir
bool uart_hay_pendiente(void)
{
    if (tx_espera_largo > 0U) {
        return true;
    }
    return false;
}

// Revisando si el DMA de transmision esta libre
bool uart_tx_libre(void)
{
    if (tx_ocupado == 0U) {
        return true;
    }
    return false;
}

// Copiando el texto del DMA y arrancando la transmision
void uart_enviar_pendiente(void)
{
    if ((tx_ocupado == 1U) || (tx_espera_largo == 0U)) {
        return; // el DMA esta ocupado o no hay nada que mandar
    }
    (void)memcpy(tx_dma, tx_espera, tx_espera_largo); // copiando el texto al  DMA
    tx_ocupado = 1U; // antes de arrancar
    if (HAL_UART_Transmit_DMA(&huart2, tx_dma, tx_espera_largo) == HAL_OK) {
        tx_espera_largo = 0U; // tx_espera queda libre para texto nuevo
    } else {
        tx_ocupado = 0U; // no arranco, se intenta en la siguiente vuelta
    }
}

// Configurando el DMA de recepcion y el de transmision
static void uart_dma_init(void)
{
    hdma_uart_rx.Instance                 = UART_DMA_STREAM_RX; // stream 5
    hdma_uart_rx.Init.Channel             = UART_DMA_CANAL_RX; // canal 4
    hdma_uart_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY; // de la UART a la memoria
    hdma_uart_rx.Init.PeriphInc           = DMA_PINC_DISABLE; // siempre lee el mismo registro DR
    hdma_uart_rx.Init.MemInc              = DMA_MINC_ENABLE; // avanza una posicion por byte
    hdma_uart_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE; // de a un byte
    hdma_uart_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE; // de a un byte
    hdma_uart_rx.Init.Mode                = DMA_NORMAL; // se detiene cuando se llena el bloque
    hdma_uart_rx.Init.Priority            = DMA_PRIORITY_HIGH; // no perder bytes que llegan
    hdma_uart_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE; // sin FIFO, modo directo
    if (HAL_DMA_Init(&hdma_uart_rx) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
    // Uniendo los dos handles
    huart2.hdmarx       = &hdma_uart_rx; // la UART sabe cual DMA usar para recibir
    hdma_uart_rx.Parent = &huart2; // el DMA sabe a cual UART avisar

    // DMA de transmision: de la memoria a la UART
    hdma_uart_tx.Instance                 = UART_DMA_STREAM_TX; // stream 6
    hdma_uart_tx.Init.Channel             = UART_DMA_CANAL_TX; // canal 4
    hdma_uart_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH; // de la memoria a la UART
    hdma_uart_tx.Init.PeriphInc           = DMA_PINC_DISABLE; // siempre escribe en el mismo registro DR
    hdma_uart_tx.Init.MemInc              = DMA_MINC_ENABLE; // avanza una posicion por byte
    hdma_uart_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE; // de a un byte
    hdma_uart_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE; // de a un byte
    hdma_uart_tx.Init.Mode                = DMA_NORMAL; // se detiene cuando termina de mandar
    hdma_uart_tx.Init.Priority            = DMA_PRIORITY_LOW; // la transmision puede esperar unos ciclos
    hdma_uart_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE; // sin FIFO, modo directo
    if (HAL_DMA_Init(&hdma_uart_tx) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
    huart2.hdmatx       = &hdma_uart_tx; // la UART sabe cual DMA usar para transmitir
    hdma_uart_tx.Parent = &huart2; // el DMA sabe a cual UART avisar
}

// Arrancando una recepcion en el bloque rx_indice_dma, termina con IDLE o con el bloque lleno
static void uart_arrancar_rx(void)
{
    if (HAL_UARTEx_ReceiveToIdle_DMA(&huart2, rx_bloque[rx_indice_dma], RX_TAMANO_BLOQUE) == HAL_OK) {
        __HAL_DMA_DISABLE_IT(&hdma_uart_rx, DMA_IT_HT); // apagando el aviso de mitad
    }
}

// Devolviendo al DMA el bloque que el main termino de leer
static void uart_soltar_bloque(void)
{
    uint8_t reanudar = 0U; // 1 si hay que volver a arrancar la recepcion

    // Pausando las interrupciones un momento para que el callback no cambie la pausa mientras la miramos
    __disable_irq(); // desconectando el timbre por un instante
    rx_listo[rx_indice_lectura] = 0U; // el bloque vuelve a ser del DMA
    reanudar = rx_pausada; // copiando la pausa
    if (reanudar == 1U) {
        rx_pausada    = 0U; // quitando la pausa
        rx_indice_dma = rx_indice_lectura; // el DMA usa el bloque que acabamos de soltar
    }
    __enable_irq(); // conectando otra vez el timbre

    if (reanudar == 1U) {
        uart_arrancar_rx(); // volviendo a arrancar la recepcion
    }

    rx_posicion = 0U; // el siguiente bloque se lee desde el principio
    if (rx_indice_lectura == 0U) {
        rx_indice_lectura = 1U; // de A pasamos a B
    } else {
        rx_indice_lectura = 0U; // de B pasamos a A
    }
}

// Copiando bytes al de espera si no cabe todo se corta
static void uart_enviar_bytes(const uint8_t *datos, uint16_t cantidad)
{
    uint16_t espacio = (uint16_t)(TX_TAMANO - tx_espera_largo); // espacio que queda

    if (cantidad > espacio) {
        cantidad = espacio; // cortando lo que no cabe
    }
    (void)memcpy(&tx_espera[tx_espera_largo], datos, cantidad); // copiando los bytes
    tx_espera_largo = (uint16_t)(tx_espera_largo + cantidad); // sumando lo que se copio
}

// Agregando un byte a la linea: eco, borrar, Enter y guardar el caracter
static void linea_agregar_byte(uint8_t nuevo)
{
    if ((nuevo == (uint8_t)'\n') && (byte_anterior == (uint8_t)'\r')) {
        // es la segunda parte de un \r\n, esa linea ya se cerro
    } else if ((nuevo == (uint8_t)'\r') || (nuevo == (uint8_t)'\n')) {
        uart_enviar_texto("\r\n"); // bajando de linea en la terminal
        linea_lista = true; // avisando al main que hay un comando
    } else if ((nuevo == BYTE_BORRAR) || (nuevo == BYTE_SUPRIMIR)) {
        if (linea_largo > 0U) {
            linea_largo--; // quitando el ultimo caracter
            uart_enviar_texto("\b \b"); // borrandolo tambien en la terminal
        }
    } else if (linea_largo < LINEA_MAX) {
        linea[linea_largo] = (char)nuevo; // guardando el caracter
        linea_largo++; // suma en 1 al largo
        uart_enviar_bytes(&nuevo, 1U); // eco del caracter, sin esperar
    } else {
        linea_muy_larga = true; // no cabe: se ignora pero se recuerda
    }
    byte_anterior = nuevo; // guardando el byte anterior
}

// Funcion de interrupcion de la USART2
void USART2_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart2); // la HAL baja las banderas y llama al callback
}

// Funcion de interrupcion del DMA1 stream 5 (recepcion)
void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_uart_rx); // la HAL baja las banderas y llama al callback
}

// Funcion de interrupcion del DMA1 stream 6 (transmision)
void DMA1_Stream6_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_uart_tx); // la HAL baja las banderas y llama al callback
}
