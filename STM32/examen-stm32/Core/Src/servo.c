// servo.c
// Servo con PWM de 50 Hz en PA6 (TIM3, sin interrupcion)
// El ancho del pulso dice el angulo: 1 ms = 0 grados, 2 ms = 180 grados
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include <stdint.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "system.h"
#include "servo.h"

// Constantes privadas
#define SERVO_PULSO_MIN_US   1000U // pulso para 0 grados
#define SERVO_PULSO_MAX_US   2000U // pulso para 180 grados
#define SERVO_ANGULO_INICIAL 90U // arranca en el centro (1.5 ms)
#define SERVO_PASO_GRADOS    10U // grados que avanza el barrido en cada tick de 500 ms

// Variables privadas
static TIM_HandleTypeDef htim_servo; // handle del timer, solo lo usa este archivo
static uint32_t servo_angulo = SERVO_ANGULO_INICIAL; // angulo actual
static bool     servo_barrido = false; // el barrido esta andando
static bool     servo_subiendo = true; // sentido del barrido

// Funciones privadas
static uint32_t servo_angulo_a_pulso(uint32_t grados);
static void     servo_aplicar(uint32_t grados);

// Configurando el PWM del servo (orden: reloj -> GPIO -> handle -> Init -> canal -> arranque)
void servo_init(void)
{
    GPIO_InitTypeDef gpio = {0}; // configuracion del pin, empieza en ceros
    TIM_OC_InitTypeDef oc = {0}; // configuracion del canal, empieza en ceros

    // 1. Activando la senal de reloj del puerto y del timer
    __HAL_RCC_GPIOA_CLK_ENABLE(); // reloj para el GPIOA
    __HAL_RCC_TIM3_CLK_ENABLE(); // reloj para el TIM3

    // 2. Configurando PA6 en funcion alterna 2
    gpio.Pin       = SERVO_PIN; // pin PA6
    gpio.Mode      = GPIO_MODE_AF_PP; // funcion alterna push pull (MODER = 10)
    gpio.Pull      = GPIO_NOPULL; // sin pull up ni pull down
    gpio.Speed     = GPIO_SPEED_FREQ_LOW; // velocidad baja, sobra para 50 Hz
    gpio.Alternate = SERVO_AF; // funcion alterna 2
    HAL_GPIO_Init(SERVO_PUERTO, &gpio); // aplicando la configuracion

    // 3. Llenando el handle: 100 MHz / 100 = 1 MHz; 1 MHz / 20000 = 50 Hz
    htim_servo.Instance               = SERVO_TIM; // usando el TIM3
    htim_servo.Init.Prescaler         = SERVO_TIM_PSC; // 99, va al registro PSC
    htim_servo.Init.CounterMode       = TIM_COUNTERMODE_UP; // contar hacia arriba
    htim_servo.Init.Period            = SERVO_TIM_ARR; // 19999, va al registro ARR
    htim_servo.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1; // sin division extra
    htim_servo.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE; // el ARR nuevo entra al final del periodo

    // 4. Aplicando la configuracion del timer
    if (HAL_TIM_PWM_Init(&htim_servo) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }

    // 5. Configurando el canal 1 en modo PWM1
    servo_angulo = SERVO_ANGULO_INICIAL; // empezando en el centro
    oc.OCMode     = TIM_OCMODE_PWM1; // alto mientras CNT < CCR1
    oc.Pulse      = servo_angulo_a_pulso(servo_angulo); // 1500 us, va al registro CCR1
    oc.OCPolarity = TIM_OCPOLARITY_HIGH; // pulso activo en alto
    oc.OCFastMode = TIM_OCFAST_DISABLE; // sin modo rapido
    if (HAL_TIM_PWM_ConfigChannel(&htim_servo, &oc, SERVO_CANAL) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }

    // 6. Arrancando la salida, sin interrupciones
    if (HAL_TIM_PWM_Start(&htim_servo, SERVO_CANAL) != HAL_OK) {
        Error_Handler(); // si falla nos quedamos en el error
    }
    servo_barrido  = false; // sin barrido al arrancar
    servo_subiendo = true;
}

// Moviendo el servo a un angulo (el comando servo para el barrido)
bool servo_set_angulo(uint32_t grados)
{
    if (grados > SERVO_ANGULO_MAX) {
        return false; // fuera de rango, el comando responde error
    }
    servo_barrido = false; // un angulo fijo para el barrido
    servo_aplicar(grados); // escribiendo el CCR1
    return true;
}

// Arrancando el barrido desde el angulo donde esta
void servo_iniciar_barrido(void)
{
    if (servo_angulo >= SERVO_ANGULO_MAX) {
        servo_subiendo = false; // ya esta arriba: empieza bajando
    } else {
        servo_subiendo = true; // empieza subiendo
    }
    servo_barrido = true;
}

// Parando el barrido donde este
void servo_parar_barrido(void)
{
    servo_barrido = false;
}

// Dando un paso del barrido
void servo_paso_barrido(void)
{
    uint32_t nuevo = servo_angulo; // angulo siguiente

    if (servo_barrido == false) {
        return; // no hay barrido activo
    }
    if (servo_subiendo == true) {
        if ((servo_angulo + SERVO_PASO_GRADOS) >= SERVO_ANGULO_MAX) {
            nuevo = SERVO_ANGULO_MAX; // llego arriba
            servo_subiendo = false; // ahora baja
        } else {
            nuevo = servo_angulo + SERVO_PASO_GRADOS; // sigue subiendo
        }
    } else {
        if (servo_angulo <= SERVO_PASO_GRADOS) {
            nuevo = 0U; // llego abajo
            servo_subiendo = true; // ahora sube
        } else {
            nuevo = servo_angulo - SERVO_PASO_GRADOS; // sigue bajando
        }
    }
    servo_aplicar(nuevo); // escribiendo el CCR1
}

// Devolviendo el angulo actual
uint32_t servo_get_angulo(void)
{
    return servo_angulo;
}

// Devolviendo el ancho del pulso actual
uint32_t servo_get_pulso_us(void)
{
    return servo_angulo_a_pulso(servo_angulo);
}

// Revisando si el barrido esta andando
bool servo_barrido_activo(void)
{
    return servo_barrido;
}

// Pasando grados a microsegundos: se multiplica antes de dividir para no perder precision
static uint32_t servo_angulo_a_pulso(uint32_t grados)
{
    return SERVO_PULSO_MIN_US + ((grados * (SERVO_PULSO_MAX_US - SERVO_PULSO_MIN_US)) / SERVO_ANGULO_MAX);
}

// Guardando el angulo y escribiendo el CCR1
// El valor nuevo entra al final del periodo de 20 ms, asi no hay pulsos cortados
static void servo_aplicar(uint32_t grados)
{
    servo_angulo = grados; // guardando el angulo nuevo
    __HAL_TIM_SET_COMPARE(&htim_servo, SERVO_CANAL, servo_angulo_a_pulso(grados)); // escribiendo el CCR1
}
