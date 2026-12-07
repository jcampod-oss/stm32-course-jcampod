// adc.c
// ADC1 con 2 canales (joystick X en PA4, Y en PB0), 12 bits
// El TIM2 dispara cada conversion sin interrupcion y el DMA2 guarda los datos X,Y,X,Y...
// Al llenarse se separan en adc_x y adc_y
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "system.h"
#include "callbacks.h"
#include "uart.h"
#include "adc.h"

// Constantes privadas
#define ADC_BUFFER_TAMANO     1024U // 512 de X + 512 de Y, intercalados
#define ADC_LINEAS_POR_TROZO  16U // lineas del volcado que se arman en cada STATE_ADC_ENVIAR
#define ADC_LINEA_TAMANO      16U // "4095\t4095\r\n" son 11 caracteres, con margen
#define ADC_TEXTO_TAMANO      96U // para la cabecera del volcado

// Variables privadas
static ADC_HandleTypeDef hadc1; // handle del ADC1
static DMA_HandleTypeDef hdma_adc; // handle del DMA2 stream 0
static TIM_HandleTypeDef htim_adc; // handle del TIM2 (disparo)

static uint16_t adc_buffer_dma[ADC_BUFFER_TAMANO]; // lo llena el DMA: X, Y, X, Y...
static uint16_t adc_x[ADC_MUESTRAS]; // 512 muestras del eje X (12 bits no caben en 8: uint16_t)
static uint16_t adc_y[ADC_MUESTRAS]; // 512 muestras del eje Y

static uint32_t adc_fs_hz = ADC_FS_INICIAL_HZ; // frecuencia de muestreo por canal
static volatile uint8_t adc_hubo_error = 0U; // 1 si hubo overrun en la captura actual
static bool     adc_captura_lista = false; // ya hay al menos una captura completa
static uint32_t adc_promedio_x = 0U; // promedio de X de la ultima captura
static uint32_t adc_promedio_y = 0U; // promedio de Y de la ultima captura
static bool     volcado_pedido = false; // el comando adc pidio mandar la siguiente captura
static bool     volcado_activo = false; // se estan mandando las lineas
static uint32_t volcado_indice = 0U; // siguiente muestra que se manda

// Funciones privadas
static void     adc_tim_init(void);
static void     adc_canales_init(void);
static void     adc_dma_init(void);
static bool     adc_arrancar_captura(void);
static void     adc_parar_captura(void);
static uint32_t adc_calcular_arr(uint32_t frecuencia_hz);

// Configurando todo lo del ADC (orden: reloj -> GPIO -> timer -> ADC -> canales -> DMA -> NVIC -> arranque)
void adc_init(void)
{
    GPIO_InitTypeDef gpio = {0}; // configuracion de los pines, empieza en ceros

    // 1. Activando la senal de reloj
    __HAL_RCC_ADC1_CLK_ENABLE(); // reloj para el ADC1
    __HAL_RCC_GPIOA_CLK_ENABLE(); // reloj para el GPIOA (PA4)
    __HAL_RCC_GPIOB_CLK_ENABLE(); // reloj para el GPIOB (PB0)
    __HAL_RCC_DMA2_CLK_ENABLE(); // reloj para el DMA2, antes de HAL_DMA_Init
    __HAL_RCC_TIM2_CLK_ENABLE(); // reloj para el TIM2

    // 2. Configurando PA4 y PB0 como entradas analogicas (en analogico NO aguantan 5 V)
    gpio.Pin  = ADC_PIN_X; // PA4
    gpio.Mode = GPIO_MODE_ANALOG; // modo analogico
    gpio.Pull = GPIO_NOPULL; // sin pull up ni pull down
    HAL_GPIO_Init(ADC_PUERTO_X, &gpio); // aplicando la configuracion
    gpio.Pin  = ADC_PIN_Y; // PB0
    HAL_GPIO_Init(ADC_PUERTO_Y, &gpio); // misma configuracion en el otro puerto

    // 3. Configurando el TIM2 que dispara el ADC
    adc_tim_init();

    // 4. Llenando el handle del ADC1
    hadc1.Instance                   = ADC_INSTANCIA; // usando el ADC1
    hadc1.Init.ClockPrescaler        = ADC_CLOCK_SYNC_PCLK_DIV4; // 100 MHz / 4 = 25 MHz, maximo 36 MHz
    hadc1.Init.Resolution            = ADC_RESOLUTION_12B; // 12 bits, de 0 a 4095
    hadc1.Init.ScanConvMode          = ENABLE; // convierte los 2 canales de la secuencia
    hadc1.Init.ContinuousConvMode    = DISABLE; // cada pareja X,Y la pide el timer
    hadc1.Init.DiscontinuousConvMode = DISABLE; // la secuencia completa con un solo disparo
    hadc1.Init.NbrOfDiscConversion   = 0U; // no se usa
    hadc1.Init.ExternalTrigConv      = ADC_EXTERNALTRIGCONV_T2_TRGO; // disparo = TIM2_TRGO (EXTSEL)
    hadc1.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIGCONVEDGE_RISING; // en el flanco de subida (EXTEN)
    hadc1.Init.DataAlign             = ADC_DATAALIGN_RIGHT; // dato a la derecha, los 4 bits altos en 0
    hadc1.Init.NbrOfConversion       = 2U; // X y Y
    hadc1.Init.DMAContinuousRequests = DISABLE; // al llenar los 1024 datos el ADC deja de pedir DMA
    hadc1.Init.EOCSelection          = ADC_EOC_SEQ_CONV; // fin de conversion al terminar la secuencia

    // 5. Aplicando la configuracion
    if (HAL_ADC_Init(&hadc1) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }

    // 6. Configurando la secuencia: primero X (rango 1) y despues Y (rango 2)
    adc_canales_init();

    // 7. Configurando el DMA2 stream 0
    adc_dma_init();

    // 8. Habilitando las interrupciones: el stream del DMA (lleno) y el ADC (solo overrun)
    HAL_NVIC_SetPriority(ADC_DMA_IRQ, PRIO_ADC, 0U); // prioridad del DMA2 stream 0
    HAL_NVIC_EnableIRQ(ADC_DMA_IRQ); // habilitando la linea del NVIC
    HAL_NVIC_SetPriority(ADC_LINEA_IRQ, PRIO_ADC, 0U); // prioridad del ADC
    HAL_NVIC_EnableIRQ(ADC_LINEA_IRQ); // habilitando la linea del NVIC

    // 9. Arrancando la primera captura
    if (adc_arrancar_captura() == false) {
        Error_Handler(); // si falla nos quedamos en el error
    }
}

// Separando el buffer intercalado en los dos arreglos de 512
//   adc_x[i] = adc_buffer_dma[2 i]      adc_y[i] = adc_buffer_dma[2 i + 1]
void adc_separar_canales(void)
{
    uint32_t i = 0U; // numero de muestra
    uint32_t suma_x = 0U; // para el promedio de X (512 x 4095 cabe en 32 bits)
    uint32_t suma_y = 0U; // para el promedio de Y
    char texto[ADC_TEXTO_TAMANO]; // cabecera del volcado

    adc_parar_captura(); // la foto queda quieta mientras la copiamos

    if (adc_hubo_error == 1U) {
        (void)adc_arrancar_captura(); // hubo overrun: esta captura no sirve, se toma otra
        return;
    }

    for (i = 0U; i < ADC_MUESTRAS; i++) {
        adc_x[i] = adc_buffer_dma[2U * i]; // las posiciones pares son X
        adc_y[i] = adc_buffer_dma[(2U * i) + 1U]; // las impares son Y
        suma_x += adc_x[i];
        suma_y += adc_y[i];
    }
    adc_promedio_x = suma_x / ADC_MUESTRAS; // promedio para la LCD
    adc_promedio_y = suma_y / ADC_MUESTRAS;
    adc_captura_lista = true;

    if (volcado_pedido == true) {
        // El comando adc pidio esta captura: se manda y NO se toma otra hasta terminar
        volcado_pedido = false;
        volcado_activo = true;
        volcado_indice = 0U;
        (void)snprintf(texto, sizeof texto, "# adc: %lu samples per channel, fs = %lu Hz, 0..4095\r\n# x\ty\r\n",
                       (unsigned long)ADC_MUESTRAS, (unsigned long)adc_fs_hz); // cabecera
        uart_enviar_texto(texto);
    } else {
        (void)adc_arrancar_captura(); // tomando la siguiente foto
    }
}

// Lo que hace la interrupcion de error (overrun): solo anotar
void adc_isr_error(void)
{
    adc_hubo_error = 1U;
}

// Cambiando la frecuencia de muestreo: se para la captura, se cambia el ARR y se arranca otra
bool adc_set_frecuencia(uint32_t frecuencia_hz)
{
    if ((frecuencia_hz < ADC_FS_MIN_HZ) || (frecuencia_hz > ADC_FS_MAX_HZ)) {
        return false; // fuera de rango, el comando responde error
    }
    adc_parar_captura(); // la captura que iba ya no sirve
    __HAL_TIM_SET_AUTORELOAD(&htim_adc, adc_calcular_arr(frecuencia_hz)); // escribiendo el ARR
    // Generando un update a mano para que el ARR nuevo entre de una vez
    (void)HAL_TIM_GenerateEvent(&htim_adc, TIM_EVENTSOURCE_UPDATE);
    adc_fs_hz = frecuencia_hz; // guardando la frecuencia nueva
    if (volcado_activo == false) {
        (void)adc_arrancar_captura(); // arrancando una captura con la frecuencia nueva
    }
    return true;
}

// Devolviendo la frecuencia de muestreo actual
uint32_t adc_get_frecuencia(void)
{
    return adc_fs_hz;
}

// Pidiendo un volcado: se empieza una captura nueva y, cuando se llene, se manda por la UART
bool adc_pedir_volcado(void)
{
    if (adc_volcado_ocupado() == true) {
        return false; // ya hay un volcado pedido o andando: no se mezclan capturas
    }
    adc_parar_captura(); // descartando la captura que iba (pudo empezar antes del comando)
    volcado_pedido = true; // la siguiente captura completa es la que se manda
    (void)adc_arrancar_captura(); // tomando una foto nueva desde ya
    return true;
}

// Revisando si hay un volcado pedido o andando
bool adc_volcado_ocupado(void)
{
    if ((volcado_pedido == true) || (volcado_activo == true)) {
        return true;
    }
    return false;
}

// Revisando si se estan mandando lineas del volcado
bool adc_volcado_activo(void)
{
    return volcado_activo;
}

// Mandando unas lineas del volcado: (dos columnas para CoolTerm)
// Se llama solo cuando la UART no tiene texto esperando, asi nunca se pierde nada
void adc_enviar_trozo(void)
{
    char linea[ADC_LINEA_TAMANO]; // una linea del volcado
    uint32_t n = 0U; // lineas armadas en este trozo

    if (volcado_activo == false) {
        return; // no hay volcado
    }
    for (n = 0U; (n < ADC_LINEAS_POR_TROZO) && (volcado_indice < ADC_MUESTRAS); n++) {
        (void)snprintf(linea, sizeof linea, "%u\t%u\r\n",
                       (unsigned int)adc_x[volcado_indice], (unsigned int)adc_y[volcado_indice]); 
        uart_enviar_texto(linea);// pasa los numero del adc a texto y los pone en la cola de la huart
        volcado_indice++;
    }
    if (volcado_indice >= ADC_MUESTRAS) {
        uart_enviar_texto("# end of adc data\r\n> "); // fin del volcado y prompt
        volcado_activo = false;
        (void)adc_arrancar_captura(); // ya se puede tomar la siguiente foto
    }
}

// Revisando si ya hay al menos una captura completa
bool adc_hay_captura(void)
{
    return adc_captura_lista;
}

// Devolviendo el promedio de X de la ultima captura
uint32_t adc_get_promedio_x(void)
{
    return adc_promedio_x;
}

// Devolviendo el promedio de Y de la ultima captura
uint32_t adc_get_promedio_y(void)
{
    return adc_promedio_y;
}

// Configurando el TIM2: base de tiempo + TRGO en cada update, SIN interrupcion
static void adc_tim_init(void)
{
    TIM_MasterConfigTypeDef maestro = {0}; // configuracion de la salida TRGO

    htim_adc.Instance               = ADC_TIM; // usando el TIM2 (32 bits)
    htim_adc.Init.Prescaler         = ADC_TIM_PSC; // 0, el contador va a 100 MHz
    htim_adc.Init.CounterMode       = TIM_COUNTERMODE_UP; // contar hacia arriba
    htim_adc.Init.Period            = adc_calcular_arr(adc_fs_hz); // 1999 para 50 kHz, va al ARR
    htim_adc.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1; // sin division extra
    htim_adc.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; // el ARR nuevo entra al final del periodo
    if (HAL_TIM_Base_Init(&htim_adc) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }

    // TRGO = update: un pulso cada vez que el contador llega al ARR
    maestro.MasterOutputTrigger = TIM_TRGO_UPDATE; // pulso de salida en cada vuelta del contador
    maestro.MasterSlaveMode     = TIM_MASTERSLAVEMODE_DISABLE; // el TIM2 no espera a ningun otro timer
    if (HAL_TIMEx_MasterConfigSynchronization(&htim_adc, &maestro) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
}

// Configurando la secuencia de 2 canales: primero X (rango 1) y despues Y (rango 2)
static void adc_canales_init(void)
{
    ADC_ChannelConfTypeDef canal = {0}; // configuracion de cada canal, empieza en ceros

    canal.Channel      = ADC_CANAL_X; // canal 4 = PA4
    canal.Rank         = 1U; // primero en la secuencia
    canal.SamplingTime = ADC_MUESTREO; // 56 ciclos
    if (HAL_ADC_ConfigChannel(&hadc1, &canal) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
    canal.Channel      = ADC_CANAL_Y; // canal 8 = PB0
    canal.Rank         = 2U; // segundo en la secuencia
    canal.SamplingTime = ADC_MUESTREO; // 56 ciclos
    if (HAL_ADC_ConfigChannel(&hadc1, &canal) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
}

// Configurando el DMA2 stream 0 canal 0 para el ADC1
static void adc_dma_init(void)
{
    hdma_adc.Instance                 = ADC_DMA_STREAM; // DMA2 stream 0
    hdma_adc.Init.Channel             = ADC_DMA_CANAL; // canal 0
    hdma_adc.Init.Direction           = DMA_PERIPH_TO_MEMORY; // del ADC a la memoria
    hdma_adc.Init.PeriphInc           = DMA_PINC_DISABLE; // siempre lee del mismo lugar del ADC
    hdma_adc.Init.MemInc              = DMA_MINC_ENABLE; // avanza una posicion por dato
    hdma_adc.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD; // datos de 16 bits
    hdma_adc.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD; // uint16_t en memoria
    hdma_adc.Init.Mode                = DMA_NORMAL; // se detiene a los 1024 datos: cada captura es una foto
    hdma_adc.Init.Priority            = DMA_PRIORITY_HIGH; // es el dato en tiempo real
    hdma_adc.Init.FIFOMode            = DMA_FIFOMODE_DISABLE; // sin FIFO, modo directo
    if (HAL_DMA_Init(&hdma_adc) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
    // Uniendo los dos handles
    hadc1.DMA_Handle = &hdma_adc; // el ADC sabe cual DMA usar
    hdma_adc.Parent  = &hadc1; // el DMA sabe a cual ADC avisar
}

// Arrancando una captura: primero el ADC con su DMA (queda esperando el disparo) y despues el timer
static bool adc_arrancar_captura(void)
{
    adc_hubo_error = 0U; // captura nueva, sin errores
    // Prendiendo el ADC con su DMA: no convierte hasta que llegue el pulso del TIM2
    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_buffer_dma, ADC_BUFFER_TAMANO) != HAL_OK) {
        return false;
    }
    if (HAL_TIM_Base_Start(&htim_adc) != HAL_OK) { // sin _IT: el timer cuenta sin interrupcion
        return false;
    }
    return true;
}

// Deteniendo la captura: primero el timer (no mas disparos) y despues el ADC y su DMA
static void adc_parar_captura(void)
{
    (void)HAL_TIM_Base_Stop(&htim_adc); // parando el timer
    (void)HAL_ADC_Stop_DMA(&hadc1); // apagando el ADC y su DMA
    adc_lleno_flag = 0U; // si ya habia llegado el aviso de esta captura, ya no sirve
}

// Calculando el ARR del TIM2 para una frecuencia, redondeando al entero mas cercano
// ARR + 1 = (100 MHz + fs / 2) / fs   (por ejemplo 50 kHz -> 2000 -> ARR = 1999)
static uint32_t adc_calcular_arr(uint32_t frecuencia_hz)
{
    return ((RELOJ_TIMERS_HZ + (frecuencia_hz / 2U)) / frecuencia_hz) - 1U;
}

// Funcion de interrupcion del DMA2 stream 0 (el buffer del ADC se lleno)
void DMA2_Stream0_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_adc); // la HAL baja las banderas y llama a HAL_ADC_ConvCpltCallback
}

// Funcion de interrupcion del ADC
void ADC_IRQHandler(void)
{
    HAL_ADC_IRQHandler(&hadc1); // la HAL baja la bandera y llama a HAL_ADC_ErrorCallback
}
