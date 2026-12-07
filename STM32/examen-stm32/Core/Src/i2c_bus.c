// i2c_bus.c
// I2C1 con DMA compartido por el DS1307 y la LCD
// Solo un dueno del bus a la vez: lo toma, arranca su transferencia y lo suelta cuando llega el callback
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "system.h"
#include "callbacks.h"
#include "i2c_bus.h"

// Constantes privadas
#define I2C_LIMITE_MS     100U // una transferencia no puede tardar mas que eso
                      
// Variables privadas
static I2C_HandleTypeDef hi2c1; // handle del I2C1
static DMA_HandleTypeDef hdma_i2c_rx; // handle del DMA de recepcion
static DMA_HandleTypeDef hdma_i2c_tx; // handle del DMA de transmision

static i2c_dueno_t dueno_actual = I2C_DUENO_NINGUNO; // quien usa el bus ahora
static uint32_t    inicio_ms = 0U; // cuando arranco la transferencia
static bool        fallo_al_arrancar = false; // la HAL devolvio error al arrancar
static uint32_t    ultimo_error = 0U; // codigo de error de la ultima falla (hi2c1.ErrorCode)
static uint32_t    fallas_seguidas[NUM_I2C_DUENOS]; // fallas seguidas de cada dueno

// Funciones privadas
static void i2c_dma_init(void);
static void i2c_bus_tomar(i2c_dueno_t dueno);
static bool i2c_bus_vencido(void);

// Configurando el I2C1
void i2c_bus_init(void)
{
    GPIO_InitTypeDef gpio = {0}; // configuracion de los pines, empieza en ceros
    uint32_t i = 0U; // recorre los dueños

    // 1. Activando la senal de reloj
    __HAL_RCC_I2C1_CLK_ENABLE(); // reloj para el I2C1
    __HAL_RCC_GPIOB_CLK_ENABLE(); // reloj para el GPIOB
    __HAL_RCC_DMA1_CLK_ENABLE(); // reloj para el DMA1

    // 2. Configurando PB8 (SCL) y PB9 (SDA) en AF4, open drain, SIN pull up interna
    gpio.Pin       = I2C_PIN_SCL | I2C_PIN_SDA; // pines PB8 y PB9
    gpio.Mode      = GPIO_MODE_AF_OD; // funcion alterna open drain (MODER = 10, OTYPER = 1)
    gpio.Pull      = GPIO_NOPULL; // sin pull up ni pull down internas (PUPDR = 00)
    gpio.Speed     = GPIO_SPEED_FREQ_LOW; // velocidad baja, sobra para 80 kHz
    gpio.Alternate = I2C_AF; // funcion alterna 4
    HAL_GPIO_Init(I2C_PUERTO, &gpio); // aplicando la configuracion

    // 3. Llenando el handle del I2C1
    hi2c1.Instance             = I2C_INSTANCIA; // usando el I2C1
    hi2c1.Init.ClockSpeed      = I2C_VELOCIDAD_HZ; // kHz
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2; // solo importa en modo rapido
    hi2c1.Init.OwnAddress1     = 0U; // no se necesita porque nada le habla al micro
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT; // direcciones de 7 bits
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE; // una sola direccion propia
    hi2c1.Init.OwnAddress2     = 0U; // no se usa
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE; // sin llamada general
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE; // el esclavo puede estirar el reloj

    // 4. Aplicando la configuracion
    if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }

    // 5. Configurando los dos DMA
    i2c_dma_init();

    // 6. Habilitando las 4 lineas del NVIC: eventos, errores y los dos streams
    HAL_NVIC_SetPriority(I2C_EVENTOS_IRQ, PRIO_I2C, 0U); // prioridad de los eventos del I2C1
    HAL_NVIC_EnableIRQ(I2C_EVENTOS_IRQ); // habilitando la linea del NVIC
    HAL_NVIC_SetPriority(I2C_ERRORES_IRQ, PRIO_I2C, 0U); // prioridad de los errores del I2C1
    HAL_NVIC_EnableIRQ(I2C_ERRORES_IRQ); // habilitando la linea del NVIC
    HAL_NVIC_SetPriority(I2C_DMA_RX_IRQ, PRIO_I2C, 0U); // prioridad del stream 0
    HAL_NVIC_EnableIRQ(I2C_DMA_RX_IRQ); // habilitando la linea del NVIC
    HAL_NVIC_SetPriority(I2C_DMA_TX_IRQ, PRIO_I2C, 0U); // prioridad del stream 7
    HAL_NVIC_EnableIRQ(I2C_DMA_TX_IRQ); // habilitando la linea del NVIC

    // 7. El bus empieza libre y sin fallas
    dueno_actual = I2C_DUENO_NINGUNO;
    fallo_al_arrancar = false;
    for (i = 0U; i < NUM_I2C_DUENOS; i++) {
        fallas_seguidas[i] = 0U; // nadie ha fallado todavia
    }
}

// Revisando si el bus esta libre: nadie lo tiene y la HAL termino lo anterior
bool i2c_bus_libre(void)
{
    if ((dueno_actual == I2C_DUENO_NINGUNO) && (HAL_I2C_GetState(&hi2c1) == HAL_I2C_STATE_READY)) {
        return true;
    }
    return false;
}

// Devolviendo quien usa el bus
i2c_dueno_t i2c_bus_dueno(void)
{
    return dueno_actual;
}

// La transferencia termino bien: el dueno ya no tiene fallas seguidas y el bus queda libre
void i2c_bus_liberar(void)
{
    if (dueno_actual < NUM_I2C_DUENOS) {
        fallas_seguidas[dueno_actual] = 0U; // salio bien, se borra la racha de fallas
    }
    dueno_actual = I2C_DUENO_NINGUNO; // el bus queda libre para el siguiente
}

// Revisando si hay una falla que no llego por callback
bool i2c_bus_falla_detectada(void)
{
    if (fallo_al_arrancar == true) {
        return true;
    }
    return i2c_bus_vencido();
}

// Cerrando una falla: guardar el error, contar la racha, reiniciar el I2C y soltar el bus
void i2c_bus_cerrar_falla(void)
{
    ultimo_error = hi2c1.ErrorCode; // guardando el error antes de reiniciar
    if (i2c_bus_vencido() == true) {
        ultimo_error |= HAL_I2C_ERROR_TIMEOUT; // la transferencia nunca termino
    }
    // Deteniendo los DMA por si alguno seguia andando (si ya estaban quietos la HAL sale de una)
    (void)HAL_DMA_Abort(&hdma_i2c_rx); // stream 0
    (void)HAL_DMA_Abort(&hdma_i2c_tx); // stream 7
    if (dueno_actual < NUM_I2C_DUENOS) {
        fallas_seguidas[dueno_actual]++; // suma en 1 a la racha de este dueno
    }

    // Reiniciando el I2C1 para que el bus no se quede trabado
    (void)HAL_I2C_DeInit(&hi2c1); // apagando el periferico
    (void)HAL_I2C_Init(&hi2c1); // configurandolo otra vez con el mismo handle

    fallo_al_arrancar = false; // la falla ya se atendio
    dueno_actual = I2C_DUENO_NINGUNO; // el bus queda libre
}

// Devolviendo el codigo de error de la ultima falla
uint32_t i2c_bus_ultimo_error(void)
{
    return ultimo_error;
}

// Devolviendo cuantas veces seguidas ha fallado un dueno (para avisar solo la primera)
uint32_t i2c_bus_fallas_seguidas(i2c_dueno_t dueno)
{
    if (dueno >= NUM_I2C_DUENOS) {
        return 0U; // fuera de rango
    }
    return fallas_seguidas[dueno];
}

// Devolviendo el nombre de un dueno para los mensajes de error
const char *i2c_bus_nombre_dueno(i2c_dueno_t dueno)
{
    if (dueno == I2C_DUENO_RTC_LEER) {
        return "rtc read";
    } else if (dueno == I2C_DUENO_RTC_ESCRIBIR) {
        return "rtc write";
    } else if (dueno == I2C_DUENO_LCD) {
        return "lcd";
    } else {
        return "none";
    }
}

// Esperando que termine la transferencia que se acaba de arrancar
// Solo se usa antes del while(1), en ds1307_init() y lcd_init()
// La espera tiene limite de tiempo: si el modulo no esta conectado, el programa sigue
bool i2c_bus_esperar_fin(uint32_t limite_ms)
{
    uint32_t inicio = HAL_GetTick(); // tiempo al empezar a esperar
    i2c_dueno_t dueno = dueno_actual; // quien esta esperando

    while ((HAL_GetTick() - inicio) < limite_ms) {
        if (i2c_fin_flag == 1U) {
            i2c_fin_flag = 0U; // bajando la bandera, el main no la debe atender
            i2c_bus_liberar(); // termino bien
            return true;
        }
        if ((i2c_falla_flag == 1U) || (fallo_al_arrancar == true)) {
            break; // fallo, se cierra abajo
        }
    }

    // Fallo o se acabo el tiempo
    i2c_falla_flag = 0U; // bajando la bandera, el main no la debe atender
    i2c_bus_cerrar_falla(); // reiniciando el I2C y liberando el bus
    if (dueno < NUM_I2C_DUENOS) {
        fallas_seguidas[dueno] = 0U; // en el arranque no se cuenta: el aviso lo da el mensaje de bienvenida
    }
    return false;
}

// Leyendo registros de un esclavo por DMA (DS1307): HAL_I2C_Mem_Read_DMA
// En el bus: START, direccion+W, registro, START repetido, direccion+R, datos..., STOP
bool i2c_bus_leer_registros(i2c_dueno_t dueno, uint16_t direccion, uint16_t registro,
                            uint8_t *datos, uint16_t cantidad)
{
    if (i2c_bus_libre() == false) {
        return false; // alguien mas tiene el bus
    }
    i2c_bus_tomar(dueno); // el bus queda a nombre de este dueno
    if (HAL_I2C_Mem_Read_DMA(&hi2c1, (uint16_t)(direccion << 1U), registro, I2C_MEMADD_SIZE_8BIT,
                             datos, cantidad) != HAL_OK) {
        fallo_al_arrancar = true; // por ejemplo NACK: el modulo no contesto. Lo atiende STATE_I2C_FALLA
    }
    return true;
}

// Escribiendo registros de un esclavo por DMA (DS1307): HAL_I2C_Mem_Write_DMA
// En el bus: START, direccion+W, registro, datos..., STOP
bool i2c_bus_escribir_registros(i2c_dueno_t dueno, uint16_t direccion, uint16_t registro,
                                uint8_t *datos, uint16_t cantidad)
{
    if (i2c_bus_libre() == false) {
        return false; // alguien mas tiene el bus
    }
    i2c_bus_tomar(dueno); // el bus queda a nombre de este dueno
    if (HAL_I2C_Mem_Write_DMA(&hi2c1, (uint16_t)(direccion << 1U), registro, I2C_MEMADD_SIZE_8BIT,
                              datos, cantidad) != HAL_OK) {
        fallo_al_arrancar = true; // lo atiende STATE_I2C_FALLA
    }
    return true;
}

// Enviando bytes sueltos por DMA (LCD por el PCF8574): HAL_I2C_Master_Transmit_DMA
// En el bus: START, direccion+W, datos..., STOP
bool i2c_bus_enviar(i2c_dueno_t dueno, uint16_t direccion, uint8_t *datos, uint16_t cantidad)
{
    if (i2c_bus_libre() == false) {
        return false; // alguien mas tiene el bus
    }
    i2c_bus_tomar(dueno); // el bus queda a nombre de este dueno
    if (HAL_I2C_Master_Transmit_DMA(&hi2c1, (uint16_t)(direccion << 1U), datos, cantidad) != HAL_OK) {
        fallo_al_arrancar = true; // lo atiende STATE_I2C_FALLA
    }
    return true;
}

// Configurando el DMA de recepcion y el de transmision del I2C1
static void i2c_dma_init(void)
{
    // DMA de recepcion: de I2C_DR a la memoria
    hdma_i2c_rx.Instance                 = I2C_DMA_STREAM_RX; // stream 0
    hdma_i2c_rx.Init.Channel             = I2C_DMA_CANAL_RX; // canal 1
    hdma_i2c_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY; // del I2C a la memoria
    hdma_i2c_rx.Init.PeriphInc           = DMA_PINC_DISABLE; // siempre lee el mismo registro DR
    hdma_i2c_rx.Init.MemInc              = DMA_MINC_ENABLE; // avanza una posicion por byte
    hdma_i2c_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE; // de a un byte
    hdma_i2c_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE; // de a un byte
    hdma_i2c_rx.Init.Mode                = DMA_NORMAL; // se detiene al terminar
    hdma_i2c_rx.Init.Priority            = DMA_PRIORITY_MEDIUM; // despues de la UART RX
    hdma_i2c_rx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE; // sin FIFO, modo directo
    if (HAL_DMA_Init(&hdma_i2c_rx) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
    // Uniendo los dos handles
    hi2c1.hdmarx       = &hdma_i2c_rx; // el I2C sabe cual DMA usar para recibir
    hdma_i2c_rx.Parent = &hi2c1; // el DMA sabe a cual I2C avisar

    // DMA de transmision: de la memoria a I2C_DR
    hdma_i2c_tx.Instance                 = I2C_DMA_STREAM_TX; // stream 7
    hdma_i2c_tx.Init.Channel             = I2C_DMA_CANAL_TX; // canal 1
    hdma_i2c_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH; // de la memoria al I2C
    hdma_i2c_tx.Init.PeriphInc           = DMA_PINC_DISABLE; // siempre escribe en el mismo registro DR
    hdma_i2c_tx.Init.MemInc              = DMA_MINC_ENABLE; // avanza una posicion por byte
    hdma_i2c_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE; // de a un byte
    hdma_i2c_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE; // de a un byte
    hdma_i2c_tx.Init.Mode                = DMA_NORMAL; // se detiene al terminar
    hdma_i2c_tx.Init.Priority            = DMA_PRIORITY_LOW; // puede esperar unos ciclos
    hdma_i2c_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE; // sin FIFO, modo directo
    if (HAL_DMA_Init(&hdma_i2c_tx) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
    hi2c1.hdmatx       = &hdma_i2c_tx; // el I2C sabe cual DMA usar para transmitir
    hdma_i2c_tx.Parent = &hi2c1; // el DMA sabe a cual I2C avisar
}

// Poniendo el bus a nombre de un dueno y anotando cuando empezo
static void i2c_bus_tomar(i2c_dueno_t dueno)
{
    dueno_actual = dueno; // el bus ahora es de este dueno
    inicio_ms = HAL_GetTick(); // para saber si se demora demasiado
    fallo_al_arrancar = false; // todavia no ha fallado nada
}

// Revisando si la transferencia actual ya se demoro demasiado
static bool i2c_bus_vencido(void)
{
    if (dueno_actual == I2C_DUENO_NINGUNO) {
        return false; // no hay transferencia
    }
    if ((HAL_GetTick() - inicio_ms) > I2C_LIMITE_MS) {
        return true; // nunca llego el callback
    }
    return false;
}

// Funcion de interrupcion de los eventos del I2C1 (START, direccion, BTF, STOP...)
void I2C1_EV_IRQHandler(void)
{
    HAL_I2C_EV_IRQHandler(&hi2c1); // la HAL avanza la transferencia y llama al callback
}

// Funcion de interrupcion de los errores del I2C1 (NACK, error de bus, arbitraje)
void I2C1_ER_IRQHandler(void)
{
    HAL_I2C_ER_IRQHandler(&hi2c1); // la HAL guarda el error y llama a HAL_I2C_ErrorCallback
}

// Funcion de interrupcion del DMA1 stream 0 (recepcion del I2C1)
void DMA1_Stream0_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_i2c_rx); // la HAL baja las banderas y llama al callback
}

// Funcion de interrupcion del DMA1 stream 7 (transmision del I2C1)
void DMA1_Stream7_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_i2c_tx); // la HAL baja las banderas y llama al callback
}
