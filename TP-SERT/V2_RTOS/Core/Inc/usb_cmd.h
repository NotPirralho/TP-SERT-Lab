/* Comandos USB (R4): recepcao, montagem de linhas, parser e envio para a tarefa Control.
 *
 * Fluxo:  ISR do USB (CDC_Receive_FS) -> fila de bytes -> tarefa USB -> parser -> q_events -> Control
 * A ISR so copia bytes (xQueueSendFromISR); o parsing corre numa tarefa de prioridade baixa. */
#ifndef USB_CMD_H
#define USB_CMD_H

#include <stdint.h>
#include "app_types.h"

typedef enum
{
  PARSE_OK = 0,
  PARSE_UNKNOWN,     /* comando desconhecido      -> ERR UNKNOWN_COMMAND */
  PARSE_BAD_ARG      /* argumento invalido/falta  -> ERR BAD_ARGUMENT    */
} parse_result_t;

/* Funcao pura (sem hardware, testavel no PC). 'line' sem \r\n, ja sem espacos nas pontas.
 * Em caso de PARSE_OK preenche ev->type e ev->value. */
parse_result_t usb_cmd_parse(const char *line, app_event_t *ev);

/* Cria a fila de bytes e a tarefa USB. Chamar antes de osKernelStart(). */
void usb_cmd_init(void);

/* Chamar em CDC_Receive_FS (contexto de interrupcao) com os bytes recebidos */
void usb_cmd_rx_isr(const uint8_t *buf, uint32_t len);

/* Bytes descartados por fila de recepcao cheia */
uint32_t usb_cmd_rx_dropped(void);

#endif /* USB_CMD_H */
