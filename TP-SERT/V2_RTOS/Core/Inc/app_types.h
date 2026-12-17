/* Tipos partilhados entre modulos (V2 RTOS). */
#ifndef APP_TYPES_H
#define APP_TYPES_H

#include <stdint.h>

/* Eventos que chegam a tarefa Control pela fila q_events */
typedef enum
{
  EV_BTN_SINGLE,    /* clique simples            */
  EV_BTN_DOUBLE,    /* duplo clique              */
  EV_BTN_TRIPLE,    /* triplo clique (ou mais)   */
  EV_BTN_LONG,      /* long press                */

  /* comandos USB ja validados pelo parser; o argumento vai em 'value' */
  EV_CMD_LED1,      /* value: led_mode_t (0 OFF, 1 ON, 2 AUTO) */
  EV_CMD_LED2,
  EV_CMD_BUZ,       /* value: 1 = BUZ ON, 0 = BUZ OFF          */
  EV_CMD_MODE,      /* value: 0 = A, 1 = B                      */
  EV_CMD_STOP,
  EV_CMD_FREQ,      /* value: +1 = FREQ+, -1 = FREQ-            */
  EV_CMD_CO2,       /* value: ppm                               */
  EV_CMD_THR,       /* value: ppm                               */
  EV_CMD_STATUS,
  EV_CMD_HELP,
  EV_CMD_STACK,     /* diagnostico: folga das stacks e heap */

  EV_CO2_SAMPLE,    /* amostra de CO2 (ppm)      */
  EV_PATTERN_DONE   /* Modo B terminou sozinho   */
} event_type_t;

typedef struct
{
  event_type_t type;
  int32_t      value;      /* ppm, argumento de comando, ... */
  uint32_t     timestamp;  /* ms                              */
} app_event_t;

#endif /* APP_TYPES_H */
