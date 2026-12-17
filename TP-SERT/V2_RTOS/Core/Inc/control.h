/* Arbitragem: emergencia > comandos USB > botao (tarefa Control).
 * Por agora so recebe os eventos na fila q_events; a logica de decisao
 * e acrescentada nos passos seguintes. */
#ifndef CONTROL_H
#define CONTROL_H

#include "app_types.h"

/* Cria a fila q_events e a tarefa Control. Chamar antes de osKernelStart(),
 * e antes de button_init(). */
void control_init(void);

/* Envia um evento para a tarefa Control sem bloquear.
 * Devolve 1 se entrou na fila, 0 se a fila estava cheia (evento perdido). */
int control_post(const app_event_t *ev);

/* Eventos perdidos por fila cheia */
uint32_t control_events_lost(void);

#endif /* CONTROL_H */
