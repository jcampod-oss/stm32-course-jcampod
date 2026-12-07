// cmd_parser.h
// Parte una linea de texto en un comando y sus argumentos
// No usa hardware, se puede probar en el PC
// Autor: Juan Pablo Campo Dorian

#ifndef _CMD_PARSER_H_
#define _CMD_PARSER_H_

#include <stdbool.h>
#include <stdint.h>

#define CMD_MAX_ARGS  4U // maximo de argumentos por comando

// Lista de comandos que existen
typedef enum {
    CMD_HELP,     // help
    CMD_MCO,      // mco, mco src <hsi|lse|pll>, mco div <1..5>
    CMD_SETTIME,  // settime <hh> <mm> <ss>
    CMD_SETDATE,  // setdate <dd> <mm> <aa>
    CMD_GETTIME,  // gettime
    CMD_GETDATE,  // getdate
    CMD_FS,       // fs [<hz>]
    CMD_ADC,      // adc
    CMD_SERVO,    // servo [<0..180>]
    CMD_SWEEP,    // sweep <on|off>
    CMD_UNKNOWN   // la palabra no esta en la tabla
} cmd_id_t;

// Lo que queda despues de partir la linea
typedef struct {
    cmd_id_t    id; // que comando es, CMD_UNKNOWN si no esta en la tabla
    const char *name; // la primera palabra como se escribio
    uint8_t     argc; // cuantos argumentos hay despues del nombre
    const char *argv[CMD_MAX_ARGS]; // los argumentos, cada uno termina en '\0'
    bool        too_many_args; // avisa si escribieron demasiados argumentos
} cmd_t;

// Parte la linea ahi mismo: los espacios se vuelven '\0'
// Devuelve false si la linea esta vacia
bool cmd_parse(char *line, cmd_t *cmd);

#endif // _CMD_PARSER_H_
