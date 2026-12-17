/* Botao (PA0): ISR, debounce e deteccao de padroes (tarefa Button) */
#include "button.h"

#include <stdbool.h>
#include <stdint.h>

#include "main.h"
#include "diag.h"
#include "FreeRTOS.h"
#include "task.h"

#include "app_types.h"
#include "control.h"
#include "log.h"

#define BUTTON_PORT        GPIOA
#define BUTTON_PIN         GPIO_PIN_0      /* botao azul da Discovery: premido = nivel alto */

#define BUTTON_DEBOUNCE_MS 30              /* enunciado: 20 a 50 ms          */
#define BUTTON_WINDOW_MS   400             /* janela entre cliques           */
#define BUTTON_LONG_MS     1000            /* limiar de long press           */

#define BUTTON_TASK_STACK  384             /* palavras (4 bytes)             */
#define BUTTON_TASK_PRIO   4

typedef enum
{
  PAT_NONE,        /* nada a contar                                         */
  PAT_LONG_WAIT,   /* botao premido: a contar ate ao long press             */
  PAT_WINDOW       /* botao largado: a esperar por mais um clique (400 ms)  */
} pat_t;

static TaskHandle_t s_task;

/* ---- ISR: so avisa a tarefa ------------------------------------------------ */
void button_isr(void)
{
  BaseType_t woken = pdFALSE;

  if (s_task != NULL)
  {
    vTaskNotifyGiveFromISR(s_task, &woken);
    portYIELD_FROM_ISR(woken);
  }
}

/* ---- auxiliares ------------------------------------------------------------ */
static bool pressed_now(void)
{
  return HAL_GPIO_ReadPin(BUTTON_PORT, BUTTON_PIN) == GPIO_PIN_SET;
}

static bool reached(TickType_t deadline, TickType_t now)
{
  return (int32_t)(now - deadline) >= 0;      /* seguro com a volta do contador */
}

static TickType_t ticks_until(TickType_t deadline, TickType_t now)
{
  int32_t d = (int32_t)(deadline - now);
  return (d > 0) ? (TickType_t)d : 0;
}

static void emit(event_type_t type, const char *name)
{
  app_event_t ev;

  ev.type = type;
  ev.value = 0;
  ev.timestamp = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);

  log_write(LOG_BTN, "%s", name);
  (void)control_post(&ev);
}

static void classify(uint8_t clicks)
{
  if (clicks == 1)
  {
    emit(EV_BTN_SINGLE, "SINGLE_CLICK");
  }
  else if (clicks == 2)
  {
    emit(EV_BTN_DOUBLE, "DOUBLE_CLICK");
  }
  else if (clicks >= 3)
  {
    if (clicks > 3)
    {
      log_write(LOG_BTN, "%u cliques tratados como TRIPLE", (unsigned)clicks);
    }
    emit(EV_BTN_TRIPLE, "TRIPLE_CLICK");
  }
}

/* ---- tarefa ---------------------------------------------------------------- */
static void button_task(void *arg)
{
  bool       stable = pressed_now();   /* nivel estavel atual (true = premido)  */
  bool       debouncing = false;
  TickType_t deb_deadline = 0;
  pat_t      pat = PAT_NONE;
  TickType_t pat_deadline = 0;
  uint8_t    clicks = 0;

  (void)arg;

  for (;;)
  {
    TickType_t now = xTaskGetTickCount();
    TickType_t wait = portMAX_DELAY;     /* sem nada pendente, dorme ate haver flanco */

    if (debouncing)
    {
      wait = ticks_until(deb_deadline, now);
    }
    if (pat != PAT_NONE)
    {
      TickType_t w = ticks_until(pat_deadline, now);
      if ((wait == portMAX_DELAY) || (w < wait))
      {
        wait = w;
      }
    }

    /* Espera por um flanco da ISR ou pelo fim do prazo mais proximo (sem polling) */
    if (ulTaskNotifyTake(pdTRUE, wait) != 0)
    {
      debouncing = true;                 /* cada flanco reinicia a contagem de estabilidade */
      deb_deadline = xTaskGetTickCount() + pdMS_TO_TICKS(BUTTON_DEBOUNCE_MS);
    }
    now = xTaskGetTickCount();

    /* 1) prazos dos padroes (long press ou janela de 400 ms) */
    if ((pat != PAT_NONE) && reached(pat_deadline, now))
    {
      if (pat == PAT_LONG_WAIT)
      {
        classify(clicks);                /* cliques anteriores, se existirem */
        clicks = 0;
        emit(EV_BTN_LONG, "LONG_PRESS"); /* um long press nunca conta como clique */
      }
      else /* PAT_WINDOW: terminou a janela sem novo clique */
      {
        classify(clicks);
        clicks = 0;
      }
      pat = PAT_NONE;
    }

    /* 2) debounce: so aceita o nivel se ficou estavel BUTTON_DEBOUNCE_MS */
    if (debouncing && reached(deb_deadline, now))
    {
      bool level = pressed_now();
      debouncing = false;

      if (level != stable)
      {
        stable = level;

        if (stable)                      /* premido */
        {
          pat = PAT_LONG_WAIT;
          pat_deadline = now + pdMS_TO_TICKS(BUTTON_LONG_MS);
        }
        else if (pat == PAT_LONG_WAIT)   /* largado antes do long press: e um clique */
        {
          if (clicks < UINT8_MAX)
          {
            clicks++;
          }
          pat = PAT_WINDOW;
          pat_deadline = now + pdMS_TO_TICKS(BUTTON_WINDOW_MS);
        }
        else                             /* largado depois de um long press */
        {
          pat = PAT_NONE;
        }
      }
    }
  }
}

void button_init(void)
{
  BaseType_t ok = xTaskCreate(button_task, "Button", BUTTON_TASK_STACK, NULL, BUTTON_TASK_PRIO, &s_task);
  diag_register("Button", s_task);
  configASSERT(ok == pdPASS);
  (void)ok;
}
