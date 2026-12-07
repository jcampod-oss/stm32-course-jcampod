// commands.h
// Lo que hace cada comando. No sabe nada de la UART: solo escribe la respuesta en un texto
// Autor: Juan Pablo Campo Dorian

#ifndef _COMMANDS_H_
#define _COMMANDS_H_

#include <stddef.h>
#include "cmd_parser.h"

// Ejecuta el comando y escribe la respuesta en reply (sin el salto de linea final)
void commands_execute(const cmd_t *cmd, char *reply, size_t reply_size);

#endif // _COMMANDS_H_
