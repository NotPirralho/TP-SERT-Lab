/* Log de eventos e respostas USB.
 * - log_write() e log_reply() NAO bloqueiam: se a fila estiver cheia, a linha
 *   e descartada e contada (ver log_lost(), usado no comando STATUS).
 * - Usar apenas a partir de tarefas (nunca de ISR).
 * - So a tarefa Log escreve no USB (um unico dono do CDC_Transmit_FS). */
#ifndef LOG_H
#define LOG_H

#include <stdint.h>

typedef enum
{
  LOG_BTN,
  LOG_BUZ,
  LOG_LED,
  LOG_CO2,
  LOG_CMD,
  LOG_ERR
} log_cat_t;

/* Cria a fila e a tarefa. Chamar antes de osKernelStart(). */
void log_init(void);

/* Linha de log:  [<ms>] CATEGORIA mensagem */
void log_write(log_cat_t cat, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

/* Resposta a um comando (OK, ERR ..., STATUS...): sem prefixo de tempo/categoria */
void log_reply(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Numero de linhas descartadas desde o arranque */
uint32_t log_lost(void);

/* Chamar em CDC_TransmitCplt_FS (contexto de interrupcao) */
void log_tx_complete_isr(void);

#endif /* LOG_H */
