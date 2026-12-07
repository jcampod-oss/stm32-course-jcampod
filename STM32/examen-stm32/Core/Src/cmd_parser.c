// cmd_parser.c
// Parte una linea de texto en un comando y sus argumentos
// Ejemplo: "settime 14 30 00" queda el comando settime y los argumentos 14, 30 y 00
// Autor: Juan Pablo Campo Dorian

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "cmd_parser.h"

#define CMD_LINE_LIMIT  256U // limite fijo para recorrer la linea

// Tabla que une la palabra escrita con el comando
typedef struct {
    const char *name; // palabra que se escribe en la terminal
    cmd_id_t    id; // comando que le corresponde
} cmd_entry_t;

static const cmd_entry_t cmd_table[] = {
    { "help",    CMD_HELP    },
    { "mco",     CMD_MCO     },
    { "settime", CMD_SETTIME },
    { "setdate", CMD_SETDATE },
    { "gettime", CMD_GETTIME },
    { "getdate", CMD_GETDATE },
    { "fs",      CMD_FS      },
    { "adc",     CMD_ADC     },
    { "servo",   CMD_SERVO   },
    { "sweep",   CMD_SWEEP   },
};

#define CMD_TABLE_SIZE  (sizeof cmd_table / sizeof cmd_table[0]) // cuantos comandos hay en la tabla

// Funciones privadas
static bool is_separator(char c);

// Partiendo la linea en comando y argumentos
bool cmd_parse(char *line, cmd_t *cmd)
{
    uint32_t i = 0U; // posicion en la linea o en la tabla
    bool in_word = false; // avisa si estamos dentro de una palabra

    // Limpiando el resultado antes de empezar
    cmd->id            = CMD_UNKNOWN;
    cmd->name          = NULL;
    cmd->argc          = 0U;
    cmd->too_many_args = false;
    for (i = 0U; i < CMD_MAX_ARGS; i++) {
        cmd->argv[i] = NULL; // borrando cada argumento
    }

    // Recorriendo la linea: cada espacio se vuelve '\0' y se guarda donde empieza cada palabra
    i = 0U;
    while ((line[i] != '\0') && (i < CMD_LINE_LIMIT)) {
        if (is_separator(line[i]) == true) {
            line[i] = '\0'; // cortando la palabra
            in_word = false;
        } else if (in_word == false) {
            in_word = true; // empieza una palabra nueva
            if (cmd->name == NULL) {
                cmd->name = &line[i]; // la primera palabra es el nombre
            } else if (cmd->argc < CMD_MAX_ARGS) {
                cmd->argv[cmd->argc] = &line[i]; // las demas son argumentos
                cmd->argc++;
            } else {
                cmd->too_many_args = true; // no caben mas argumentos
            }
        } else {
            // seguimos dentro de la palabra
        }
        i++;
    }

    if (cmd->name == NULL) {
        return false; // la linea estaba vacia o solo tenia espacios
    }

    // Buscando la primera palabra en la tabla
    for (i = 0U; i < CMD_TABLE_SIZE; i++) {
        if (strcmp(cmd->name, cmd_table[i].name) == 0) {
            cmd->id = cmd_table[i].id; // lo encontramos
            break;
        }
    }
    return true;
}

// Revisando si el caracter es un espacio o un tab
static bool is_separator(char c)
{
    if ((c == ' ') || (c == '\t')) {
        return true;
    }
    return false;
}
