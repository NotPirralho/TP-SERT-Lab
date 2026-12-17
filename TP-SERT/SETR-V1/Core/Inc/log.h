/**
 * @file    log.h
 * @brief   Log de eventos não bloqueante (R4).
 *
 * Formato: "[<tempo em ms>] <CATEGORIA> <mensagem>\r\n"
 *   ex.:   "[ 12345] BTN DOUBLE_CLICK"
 *
 * Uma linha que não caiba no buffer de TX é descartada e contada
 * (log_lost_count(), reportado em STATUS). Nunca espera.
 *
 * ATENÇÃO: chamar só a partir do super-loop, nunca de uma ISR
 * (o buffer de TX tem um único produtor).
 */
#ifndef LOG_H
#define LOG_H

#include <stdint.h>

#define LOG_LINE_MAX 128

/* Categorias mínimas pedidas no enunciado */
#define LOG_BTN "BTN"
#define LOG_BUZ "BUZ"
#define LOG_LED "LED"
#define LOG_CO2 "CO2"
#define LOG_CMD "CMD"
#define LOG_ERR "ERR"
#define LOG_SYS "SYS"

/* Linha de log com timestamp e categoria */
void     log_printf(const char *cat, const char *fmt, ...)
         __attribute__((format(printf, 2, 3)));

/* Linha "crua", sem timestamp: respostas OK / ERR <motivo> / STATUS / HELP */
void     log_reply(const char *fmt, ...)
         __attribute__((format(printf, 1, 2)));

uint32_t log_lost_count(void);

#endif /* LOG_H */
