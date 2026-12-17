/**
 * @file    button.c
 * @brief   R1: debounce e deteção de padrões do botão (ver button.h).
 *
 * Diagrama de estados dos padrões (relatório):
 *
 *   IDLE ──press──▶ PRESSED
 *   PRESSED ──release──▶ clicks++ ; WAIT_WINDOW
 *   PRESSED ──(premido ≥ 1000 ms)──▶ evento LONG_PRESS ; LONG_HELD
 *   LONG_HELD ──release──▶ IDLE                  (nunca conta como clique)
 *   WAIT_WINDOW ──press (< 400 ms)──▶ PRESSED
 *   WAIT_WINDOW ──(400 ms sem clique)──▶ evento SINGLE/DOUBLE/TRIPLE ; IDLE
 *
 * Decisão de design: se um long press começar com cliques pendentes na janela
 * (ex.: clique + long press), esses cliques são descartados e registados no
 * log; o long press tem prioridade porque é o gesto de silenciar a emergência.
 */
#include "button.h"
#include "app.h"
#include "log.h"
#include "main.h"
#include "meas.h"

/* ---------------- Interface com a ISR ---------------- */
static volatile uint32_t last_edge_tick;   /* instante do último flanco */
static volatile uint32_t last_edge_cyc;    /* idem, em ciclos DWT (medições) */
static volatile bool     edge_pending;

/* ---------------- Debounce ---------------- */
static bool     stable_pressed;            /* nível já filtrado */
static uint32_t last_edge_seen;

/* ---------------- Padrões ---------------- */
typedef enum { ST_IDLE, ST_PRESSED, ST_LONG_HELD, ST_WAIT_WINDOW } btn_state_t;

static btn_state_t state;
static uint32_t    t_press;
static uint32_t    t_release;
static uint8_t     clicks;

/* ---------------- Fila de eventos ---------------- */
#define EVQ_SIZE 4u
static btn_event_t evq[EVQ_SIZE];
static uint8_t     evq_head, evq_tail, evq_count;

static uint32_t press_count;
static uint32_t events_lost;

static void push_event(btn_event_t e)
{
  if (evq_count == EVQ_SIZE)
  {
    events_lost++;
    log_printf(LOG_ERR, "BTN EVENT_QUEUE_FULL");
    return;
  }
  evq[evq_head] = e;
  evq_head = (uint8_t)((evq_head + 1u) % EVQ_SIZE);
  evq_count++;
  log_printf(LOG_BTN, "%s", button_event_name(e));
}

static bool read_raw_pressed(void)
{
  /* Pull-up: premido = nível baixo */
  return HAL_GPIO_ReadPin(Button_GPIO_Port, Button_Pin) == GPIO_PIN_RESET;
}

/* Recebe as transições JÁ filtradas pelo debounce. */
static void on_press(uint32_t now)
{
  press_count++;
  if (state == ST_IDLE)
    clicks = 0;
  t_press = now;
  state = ST_PRESSED;
}

static void on_release(uint32_t now)
{
  if (state == ST_PRESSED)
  {
    clicks++;
    t_release = now;
    state = ST_WAIT_WINDOW;
  }
  else if (state == ST_LONG_HELD)
  {
    state = ST_IDLE;
  }
}

static void pattern_timeouts(uint32_t now)
{
  switch (state)
  {
    case ST_PRESSED:
      if (time_reached(now, t_press + BTN_LONG_PRESS_MS))
      {
        if (clicks > 0)
          log_printf(LOG_BTN, "PATTERN_DISCARDED clicks=%u (long press)",
                     (unsigned)clicks);
        clicks = 0;
        push_event(BTN_EVT_LONG_PRESS);
        state = ST_LONG_HELD;
      }
      break;

    case ST_WAIT_WINDOW:
      if (time_reached(now, t_release + BTN_CLICK_WINDOW_MS))
      {
        if (clicks == 1)
          push_event(BTN_EVT_SINGLE);
        else if (clicks == 2)
          push_event(BTN_EVT_DOUBLE);
        else
        {
          if (clicks > 3)
            log_printf(LOG_BTN, "CLICKS=%u treated as TRIPLE", (unsigned)clicks);
          push_event(BTN_EVT_TRIPLE);
        }
        clicks = 0;
        state = ST_IDLE;
      }
      break;

    default:
      break;
  }
}

void button_init(void)
{
  stable_pressed = read_raw_pressed();
  last_edge_seen = HAL_GetTick();
  edge_pending   = false;
  state          = stable_pressed ? ST_LONG_HELD : ST_IDLE; /* premido no arranque: ignora */
  clicks         = 0;
  evq_head = evq_tail = evq_count = 0;
}

void button_update(uint32_t now)
{
  /* 1) Debounce */
  if (edge_pending)
  {
    edge_pending   = false;
    last_edge_seen = last_edge_tick;
  }

  bool raw = read_raw_pressed();
  if (raw != stable_pressed && time_reached(now, last_edge_seen + BTN_DEBOUNCE_MS))
  {
    stable_pressed = raw;
    if (raw)
      on_press(now);
    else
      on_release(now);
  }

  /* 2) Classificação por tempo (long press e fim da janela) */
  pattern_timeouts(now);
}

btn_event_t button_get_event(void)
{
  if (evq_count == 0)
    return BTN_EVT_NONE;
  btn_event_t e = evq[evq_tail];
  evq_tail = (uint8_t)((evq_tail + 1u) % EVQ_SIZE);
  evq_count--;
  return e;
}

const char *button_event_name(btn_event_t e)
{
  switch (e)
  {
    case BTN_EVT_SINGLE:     return "SINGLE_CLICK";
    case BTN_EVT_DOUBLE:     return "DOUBLE_CLICK";
    case BTN_EVT_TRIPLE:     return "TRIPLE_CLICK";
    case BTN_EVT_LONG_PRESS: return "LONG_PRESS";
    default:                 return "NONE";
  }
}

uint32_t button_press_count(void) { return press_count; }
uint32_t button_last_edge_cycles(void) { return last_edge_cyc; }
uint32_t button_events_lost(void) { return events_lost; }

/* ---------------- ISR ----------------
 * Chamada pelo HAL a partir de EXTI15_10_IRQHandler. Curta: só regista o
 * instante e marca TP1 (alterna em cada flanco) para medir latências com o
 * analisador lógico. */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == Button_Pin)
  {
    HAL_GPIO_TogglePin(TP1_GPIO_Port, TP1_Pin);
    last_edge_cyc  = meas_cycles();
    last_edge_tick = HAL_GetTick();
    edge_pending   = true;
  }
}
