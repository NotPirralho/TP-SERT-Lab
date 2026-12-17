/**
 * @file    button.h
 * @brief   R1: leitura do botão, debounce e deteção de padrões.
 *
 * Duas máquinas de estados em cascata:
 *  1) Debounce: a ISR (EXTI, ambas as transições) só regista o instante do
 *     último flanco. O super-loop aceita o novo nível quando o pino se mantém
 *     estável durante BTN_DEBOUNCE_MS desde o último flanco.
 *  2) Padrões: com base nos flancos já filtrados, conta cliques e classifica
 *     o padrão só depois de passar BTN_CLICK_WINDOW_MS sem novo clique.
 *
 * Os eventos resultantes ficam numa pequena fila, lida com button_get_event().
 */
#ifndef BUTTON_H
#define BUTTON_H

#include <stdint.h>
#include <stdbool.h>

#define BTN_DEBOUNCE_MS       30u    /* 20–50 ms (justificar no relatório) */
#define BTN_CLICK_WINDOW_MS   400u   /* janela máxima entre cliques */
#define BTN_LONG_PRESS_MS     1000u  /* limiar de long press */

typedef enum
{
  BTN_EVT_NONE = 0,
  BTN_EVT_SINGLE,
  BTN_EVT_DOUBLE,
  BTN_EVT_TRIPLE,      /* 3 ou mais cliques */
  BTN_EVT_LONG_PRESS
} btn_event_t;

void        button_init(void);
void        button_update(uint32_t now);
btn_event_t button_get_event(void);          /* BTN_EVT_NONE se não houver */
const char *button_event_name(btn_event_t e);

/* Estatística para a métrica "perda de eventos" */
uint32_t    button_press_count(void);        /* pressões aceites (após debounce) */
uint32_t    button_events_lost(void);        /* eventos perdidos por fila cheia */

/* Instante (ciclos DWT) do último flanco visto na ISR: início da medição
 * de latência botão → buzzer. */
uint32_t    button_last_edge_cycles(void);

#endif /* BUTTON_H */
