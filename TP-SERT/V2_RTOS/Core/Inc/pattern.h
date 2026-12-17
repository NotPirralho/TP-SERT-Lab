/* Padroes temporizados do buzzer, do LED 1 e do LED 2 (R2 e R3).
 * Dois software timers geram o ritmo; a tarefa Pattern (prio 5) aplica-o ao hardware. */
#ifndef PATTERN_H
#define PATTERN_H

#include <stdint.h>

typedef enum
{
  PATTERN_IDLE,
  PATTERN_MODE_A,      /* 0,5 s ligado / 0,5 s desligado, ate ser terminado     */
  PATTERN_MODE_B,      /* 0,15 s / 0,15 s durante 3 s (10 ciclos), depois pára  */
  PATTERN_EMERGENCY    /* 0,1 s / 0,1 s, tom de 3000 Hz (usado pela emergencia) */
} pattern_mode_t;

/* Cria os timers e a tarefa. Chamar depois de outputs_init(), antes de osKernelStart(). */
void pattern_init(void);

/* Inicia um modo (substitui o que estiver ativo). A primeira batida e imediata. */
void pattern_start(pattern_mode_t mode);

/* Termina o padrao: buzzer, LED 1 e LED 2 apagados. */
void pattern_stop(void);

pattern_mode_t pattern_mode(void);
const char *pattern_mode_name(pattern_mode_t mode);

/* Tom do Modo A: 500 a 4000 Hz em passos de 250 Hz. Devolve 0 se valido, -1 se nao.
 * Aplica-se na batida seguinte, sem interromper o padrao. */
int pattern_set_freq(uint16_t hz);
uint16_t pattern_freq(void);

#endif /* PATTERN_H */
