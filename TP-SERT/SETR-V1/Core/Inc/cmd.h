/**
 * @file    cmd.h
 * @brief   Interpretação dos comandos recebidos por USB (R4).
 */
#ifndef CMD_H
#define CMD_H

#include <stdint.h>

/* Lê as linhas recebidas e responde OK / ERR <motivo>. Chamar no super-loop. */
void cmd_update(uint32_t now);

#endif /* CMD_H */
