// commands.c
// Lo que hace cada comando. No sabe nada de la UART: solo escribe la respuesta en reply
// Respuestas: "ok: ..." si funciono, "error: ..." si el valor esta mal o no se pudo,
// "usage: ..." si faltan o sobran argumentos
// Para agregar un comando: enum en cmd_parser.h, fila en cmd_table, case aqui y renglon en help
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "stm32f4xx_hal.h"
#include "config.h"
#include "system.h"
#include "commands.h"
#include "mco.h"
#include "ds1307.h"
#include "adc.h"
#include "servo.h"

#define NUMBER_MAX_CHARS  10U // limite fijo para recorrer un numero
#define TEXTO_HORA        12U // "hh:mm:ss" con margen

// Funciones privadas
static void cmd_help(char *reply, size_t reply_size);
static void cmd_mco(const cmd_t *cmd, char *reply, size_t reply_size);
static void cmd_mco_estado(char *reply, size_t reply_size);
static void cmd_mco_fuente(const char *nombre, char *reply, size_t reply_size);
static void cmd_mco_divisor(const char *texto, char *reply, size_t reply_size);
static void cmd_settime(const cmd_t *cmd, char *reply, size_t reply_size);
static void cmd_setdate(const cmd_t *cmd, char *reply, size_t reply_size);
static void cmd_gettime(char *reply, size_t reply_size);
static void cmd_getdate(char *reply, size_t reply_size);
static void cmd_fs(const cmd_t *cmd, char *reply, size_t reply_size);
static void cmd_adc(char *reply, size_t reply_size);
static void cmd_servo(const cmd_t *cmd, char *reply, size_t reply_size);
static void cmd_sweep(const cmd_t *cmd, char *reply, size_t reply_size);
static bool parse_u32(const char *text, uint32_t *value);

// Ejecutando el comando que llego
void commands_execute(const cmd_t *cmd, char *reply, size_t reply_size)
{
    if (cmd->too_many_args == true) {
        (void)snprintf(reply, reply_size, "error: too many arguments"); // escribieron demasiados argumentos
        return;
    }

    switch (cmd->id) {
        case CMD_HELP:
            cmd_help(reply, reply_size); // lista de comandos
            break;
        case CMD_MCO:
            cmd_mco(cmd, reply, reply_size); // ver o cambiar el MCO1
            break;
        case CMD_SETTIME:
            cmd_settime(cmd, reply, reply_size); // poner la hora del DS1307
            break;
        case CMD_SETDATE:
            cmd_setdate(cmd, reply, reply_size); // poner la fecha del DS1307
            break;
        case CMD_GETTIME:
            cmd_gettime(reply, reply_size); // leer la hora
            break;
        case CMD_GETDATE:
            cmd_getdate(reply, reply_size); // leer la fecha
            break;
        case CMD_FS:
            cmd_fs(cmd, reply, reply_size); // ver o cambiar la frecuencia de muestreo
            break;
        case CMD_ADC:
            if (cmd->argc != 0U) {
                (void)snprintf(reply, reply_size, "usage: adc"); // no lleva argumentos
            } else {
                cmd_adc(reply, reply_size); // capturar y mandar los 512 datos
            }
            break;
        case CMD_SERVO:
            cmd_servo(cmd, reply, reply_size); // ver o mover el servo
            break;
        case CMD_SWEEP:
            cmd_sweep(cmd, reply, reply_size); // barrido del servo
            break;
        case CMD_UNKNOWN:
        default:
            (void)snprintf(reply, reply_size, "error: unknown command '%s' (type help)", cmd->name); // comando que no existe
            break;
    }
}

// Comando help: un comando por linea (los textos seguidos el compilador los pega en uno solo)
static void cmd_help(char *reply, size_t reply_size)
{
    (void)snprintf(reply, reply_size,
                   "commands (CoolTerm 115200 8N1, end each line with Enter):\r\n"
                   "  help                    this list\r\n"
                   "  mco                     show MCO1 (PA8) source, prescaler and frequency\r\n"
                   "  mco src <hsi|lse|pll>   MCO1 source\r\n"
                   "  mco div <1..5>          MCO1 prescaler\r\n"
                   "  settime <hh> <mm> <ss>  set DS1307 time, 24 h (example: settime 14 30 00)\r\n"
                   "  setdate <dd> <mm> <yy>  set DS1307 date, year 20yy (example: setdate 28 11 26)\r\n"
                   "  gettime                 read DS1307 time\r\n"
                   "  getdate                 read DS1307 date\r\n"
                   "  fs [<hz>]               show or set ADC sample rate per channel, 1000..100000 Hz\r\n"
                   "  adc                     capture 512 samples of X (PA4) and Y (PB0) and send them\r\n"
                   "  servo [<0..180>]        show or set servo angle in degrees (stops the sweep)\r\n"
                   "  sweep <on|off>          servo sweep 0..180..0, 10 degrees every 500 ms");
}

// Comando mco: sin argumentos muestra el estado; "mco src <x>" o "mco div <n>" lo cambian
static void cmd_mco(const cmd_t *cmd, char *reply, size_t reply_size)
{
    if (cmd->argc == 0U) {
        cmd_mco_estado(reply, reply_size); // solo mostrar
    } else if (cmd->argc != 2U) {
        (void)snprintf(reply, reply_size, "usage: mco | mco src <hsi|lse|pll> | mco div <1..5>");
    } else if (strcmp(cmd->argv[0], "src") == 0) {
        cmd_mco_fuente(cmd->argv[1], reply, reply_size); // cambiar la fuente
    } else if (strcmp(cmd->argv[0], "div") == 0) {
        cmd_mco_divisor(cmd->argv[1], reply, reply_size); // cambiar el preescaler
    } else {
        (void)snprintf(reply, reply_size, "usage: mco | mco src <hsi|lse|pll> | mco div <1..5>");
    }
}

// Mostrando la fuente, el preescaler y la frecuencia que deberia verse en PA8
static void cmd_mco_estado(char *reply, size_t reply_size)
{
    const char *lse_texto = "lse not ready"; // estado de la LSE

    if (system_lse_lista() == true) {
        lse_texto = "lse ready";
    }
    (void)snprintf(reply, reply_size, "ok: mco1 (PA8) = %s / %lu = %lu Hz, %s",
                   mco_nombre_fuente(mco_get_fuente()), (unsigned long)mco_get_divisor(),
                   (unsigned long)mco_get_frecuencia_hz(), lse_texto);
}

// mco src <hsi|lse|pll>
static void cmd_mco_fuente(const char *nombre, char *reply, size_t reply_size)
{
    uint32_t fuente = 0U; // fuente pedida

    if (strcmp(nombre, "hsi") == 0) {
        fuente = MCO_FUENTE_HSI;
    } else if (strcmp(nombre, "lse") == 0) {
        fuente = MCO_FUENTE_LSE;
    } else if (strcmp(nombre, "pll") == 0) {
        fuente = MCO_FUENTE_PLL;
    } else {
        (void)snprintf(reply, reply_size, "error: '%s' is not hsi, lse or pll", nombre); // fuente que no existe
        return;
    }

    if ((fuente == MCO_FUENTE_LSE) && (system_lse_lista() == false)) {
        (void)snprintf(reply, reply_size, "error: lse is not ready (no 32.768 kHz crystal?), mco1 stays on %s",
                       mco_nombre_fuente(mco_get_fuente())); // la LSE no arranco
        return;
    }
    if (mco_set_fuente(fuente) == false) {
        (void)snprintf(reply, reply_size, "error: could not change mco1 source"); // no deberia pasar
        return;
    }
    (void)snprintf(reply, reply_size, "ok: mco1 = %s / %lu = %lu Hz", mco_nombre_fuente(fuente),
                   (unsigned long)mco_get_divisor(), (unsigned long)mco_get_frecuencia_hz());
}

// mco div <1..5>
static void cmd_mco_divisor(const char *texto, char *reply, size_t reply_size)
{
    uint32_t divisor = 0U; // preescaler pedido

    if (parse_u32(texto, &divisor) == false) {
        (void)snprintf(reply, reply_size, "error: '%s' is not a number", texto); // no es un numero
    } else if (mco_set_divisor(divisor) == false) {
        (void)snprintf(reply, reply_size, "error: mco div accepts %lu to %lu",
                       (unsigned long)MCO_DIVISOR_MIN, (unsigned long)MCO_DIVISOR_MAX); // fuera de rango
    } else {
        (void)snprintf(reply, reply_size, "ok: mco1 = %s / %lu = %lu Hz", mco_nombre_fuente(mco_get_fuente()),
                       (unsigned long)divisor, (unsigned long)mco_get_frecuencia_hz()); // todo bien
    }
}

// settime <hh> <mm> <ss>: escribe la hora en el DS1307 por DMA (CH = 0, modo 24 h)
static void cmd_settime(const cmd_t *cmd, char *reply, size_t reply_size)
{
    uint32_t hora = 0U; // valores que escribieron
    uint32_t minuto = 0U;
    uint32_t segundo = 0U;

    if (cmd->argc != 3U) {
        (void)snprintf(reply, reply_size, "usage: settime <hh> <mm> <ss>"); // faltan o sobran
    } else if ((parse_u32(cmd->argv[0], &hora) == false) || (parse_u32(cmd->argv[1], &minuto) == false) ||
               (parse_u32(cmd->argv[2], &segundo) == false)) {
        (void)snprintf(reply, reply_size, "error: hh mm ss must be numbers"); // alguno no es numero
    } else if (ds1307_hora_valida(hora, minuto, segundo) == false) {
        (void)snprintf(reply, reply_size, "error: hh 0..23, mm 0..59, ss 0..59"); // fuera de rango
    } else if (ds1307_escribir_hora(hora, minuto, segundo) == false) {
        (void)snprintf(reply, reply_size, "error: i2c busy, try again"); // el bus estaba ocupado
    } else {
        (void)snprintf(reply, reply_size, "ok: time set to %02lu:%02lu:%02lu (24 h, clock running)",
                       (unsigned long)hora, (unsigned long)minuto, (unsigned long)segundo);
    }
}

// setdate <dd> <mm> <aa>: escribe la fecha en el DS1307 por DMA
static void cmd_setdate(const cmd_t *cmd, char *reply, size_t reply_size)
{
    uint32_t dia = 0U; // valores que escribieron
    uint32_t mes = 0U;
    uint32_t anio = 0U;

    if (cmd->argc != 3U) {
        (void)snprintf(reply, reply_size, "usage: setdate <dd> <mm> <yy>"); // faltan o sobran
    } else if ((parse_u32(cmd->argv[0], &dia) == false) || (parse_u32(cmd->argv[1], &mes) == false) ||
               (parse_u32(cmd->argv[2], &anio) == false)) {
        (void)snprintf(reply, reply_size, "error: dd mm yy must be numbers"); // alguno no es numero
    } else if (ds1307_fecha_valida(dia, mes, anio) == false) {
        (void)snprintf(reply, reply_size, "error: not a real date (yy is 00..99 = 2000..2099)"); // fecha que no existe
    } else if (ds1307_escribir_fecha(dia, mes, anio) == false) {
        (void)snprintf(reply, reply_size, "error: i2c busy, try again"); // el bus estaba ocupado
    } else {
        (void)snprintf(reply, reply_size, "ok: date set to %02lu/%02lu/%02lu",
                       (unsigned long)dia, (unsigned long)mes, (unsigned long)anio);
    }
}

// gettime: la hora que se leyo del DS1307 (se lee por DMA cada 500 ms)
static void cmd_gettime(char *reply, size_t reply_size)
{
    char hora[TEXTO_HORA]; // "hh:mm:ss"

    if (ds1307_datos_validos() == false) {
        (void)snprintf(reply, reply_size, "error: no data from ds1307 (check wiring and VCC 5 V)");
        return;
    }
    ds1307_texto_hora(hora, sizeof hora);
    if (ds1307_reloj_detenido() == true) {
        (void)snprintf(reply, reply_size, "ok: %s (clock stopped, CH = 1: use settime)", hora);
    } else {
        (void)snprintf(reply, reply_size, "ok: %s", hora);
    }
}

// getdate: la fecha que se leyo del DS1307
static void cmd_getdate(char *reply, size_t reply_size)
{
    char fecha[TEXTO_HORA]; // "dd/mm/aa"

    if (ds1307_datos_validos() == false) {
        (void)snprintf(reply, reply_size, "error: no data from ds1307 (check wiring and VCC 5 V)");
        return;
    }
    ds1307_texto_fecha(fecha, sizeof fecha);
    (void)snprintf(reply, reply_size, "ok: %s", fecha);
}

// fs [<hz>]: muestra o cambia la frecuencia de muestreo (cambia el ARR del TIM2)
static void cmd_fs(const cmd_t *cmd, char *reply, size_t reply_size)
{
    uint32_t hz = 0U; // valor que escribieron

    if (cmd->argc == 0U) {
        hz = adc_get_frecuencia();
        (void)snprintf(reply, reply_size, "ok: fs = %lu Hz per channel, 512 samples = %lu us",
                       (unsigned long)hz, (unsigned long)(512000000U / hz)); // ventana en microsegundos
    } else if (cmd->argc != 1U) {
        (void)snprintf(reply, reply_size, "usage: fs [<hz>]"); // sobran argumentos
    } else if (parse_u32(cmd->argv[0], &hz) == false) {
        (void)snprintf(reply, reply_size, "error: '%s' is not a number", cmd->argv[0]); // no es un numero
    } else if (adc_volcado_ocupado() == true) {
        (void)snprintf(reply, reply_size, "error: adc data is being sent, try again"); // no mezclar capturas
    } else if (adc_set_frecuencia(hz) == false) {
        (void)snprintf(reply, reply_size, "error: fs accepts %lu to %lu Hz",
                       (unsigned long)ADC_FS_MIN_HZ, (unsigned long)ADC_FS_MAX_HZ); // fuera de rango
    } else {
        (void)snprintf(reply, reply_size, "ok: fs = %lu Hz per channel, 512 samples = %lu us",
                       (unsigned long)hz, (unsigned long)(512000000U / hz));
    }
}

// adc: pide una captura nueva de 512 muestras por canal y la manda en dos columnas (x y)
static void cmd_adc(char *reply, size_t reply_size)
{
    if (adc_pedir_volcado() == false) {
        (void)snprintf(reply, reply_size, "error: adc data is already being sent, wait for '# end'"); // ya hay uno
        return;
    }
    (void)snprintf(reply, reply_size, "ok: capturing 512 samples per channel at %lu Hz, then sending x y",
                   (unsigned long)adc_get_frecuencia());
}

// servo [<0..180>]: muestra o cambia el angulo (y para el barrido)
static void cmd_servo(const cmd_t *cmd, char *reply, size_t reply_size)
{
    uint32_t grados = 0U; // valor que escribieron
    const char *barrido = "off"; // estado del barrido

    if (cmd->argc == 0U) {
        if (servo_barrido_activo() == true) {
            barrido = "on";
        }
        (void)snprintf(reply, reply_size, "ok: servo %lu deg, pulse %lu us, sweep %s",
                       (unsigned long)servo_get_angulo(), (unsigned long)servo_get_pulso_us(), barrido);
    } else if (cmd->argc != 1U) {
        (void)snprintf(reply, reply_size, "usage: servo [<0..180>]"); // sobran argumentos
    } else if (parse_u32(cmd->argv[0], &grados) == false) {
        (void)snprintf(reply, reply_size, "error: '%s' is not a number", cmd->argv[0]); // no es un numero
    } else if (servo_set_angulo(grados) == false) {
        (void)snprintf(reply, reply_size, "error: servo accepts 0 to %lu degrees",
                       (unsigned long)SERVO_ANGULO_MAX); // fuera de rango
    } else {
        (void)snprintf(reply, reply_size, "ok: servo %lu deg, pulse %lu us",
                       (unsigned long)grados, (unsigned long)servo_get_pulso_us()); // todo bien
    }
}

// sweep <on|off>: arranca o para el barrido del servo
static void cmd_sweep(const cmd_t *cmd, char *reply, size_t reply_size)
{
    if (cmd->argc != 1U) {
        (void)snprintf(reply, reply_size, "usage: sweep <on|off>"); // falta o sobra
    } else if (strcmp(cmd->argv[0], "on") == 0) {
        servo_iniciar_barrido();
        (void)snprintf(reply, reply_size, "ok: sweep on (from %lu deg)", (unsigned long)servo_get_angulo());
    } else if (strcmp(cmd->argv[0], "off") == 0) {
        servo_parar_barrido();
        (void)snprintf(reply, reply_size, "ok: sweep off at %lu deg", (unsigned long)servo_get_angulo());
    } else {
        (void)snprintf(reply, reply_size, "usage: sweep <on|off>"); // otra palabra
    }
}

// Pasando un texto como "1234" al numero 1234
// Solo acepta digitos; si es muy grande se queda en UINT32_MAX y despues lo rechaza el rango
static bool parse_u32(const char *text, uint32_t *value)
{
    uint32_t result = 0U; // numero que se va armando
    uint32_t i = 0U; // posicion en el texto

    if (text[0] == '\0') {
        return false; // texto vacio
    }
    while ((text[i] != '\0') && (i < NUMBER_MAX_CHARS)) {
        if ((text[i] < '0') || (text[i] > '9')) {
            return false; // no es un digito
        }
        if (result > 99999999U) {
            result = UINT32_MAX; // muy grande, despues lo rechaza el rango
        } else {
            result = (result * 10U) + (uint32_t)(text[i] - '0'); // agregando el digito
        }
        i++;
    }
    if (text[i] != '\0') {
        return false; // el numero tenia demasiados digitos
    }
    *value = result; // guardando el numero
    return true;
}
