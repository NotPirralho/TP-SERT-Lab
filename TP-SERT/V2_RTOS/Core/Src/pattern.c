/* Padroes temporizados do buzzer e dos LEDs (software timers e tarefa Pattern) */
#include "pattern.h"

#include <stdbool.h>

#include "diag.h"
#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"

#include "app_types.h"
#include "control.h"
#include "log.h"
#include "outputs.h"

#define PATTERN_TASK_STACK 256      /* palavras (4 bytes); confirmar com HighWaterMark */
#define PATTERN_TASK_PRIO  5

#define BIT_BUZ   (1u << 0)         /* aviso do timer do buzzer */
#define BIT_LED2  (1u << 1)         /* aviso do timer do LED 2  */

#define LED2_TICK_MS      100u      /* 5 Hz = 100 ms ligado / 100 ms desligado          */
#define LED2_CYCLE_TICKS  30u       /* repete a cada 3 s                                */
#define LED2_BLINK_TICKS  10u       /* pisca durante 1 s (10 ticks de 100 ms)           */

#define TIMER_CMD_WAIT    pdMS_TO_TICKS(10)

#define FREQ_MIN_HZ   500u
#define FREQ_MAX_HZ   4000u
#define FREQ_STEP_HZ  250u
#define FREQ_DEFAULT  2000u

typedef struct
{
  uint32_t half_ms;         /* duracao de meio ciclo (ligado ou desligado)        */
  uint16_t fixed_tone;      /* 0 = usa a frequencia ajustavel do Modo A           */
  uint16_t max_toggles;     /* 0 = sem fim; senao termina apos este n. de trocas  */
} mode_cfg_t;

static const mode_cfg_t s_cfg[] =
{
  [PATTERN_IDLE]      = {   0,    0,  0 },
  [PATTERN_MODE_A]    = { 500,    0,  0 },
  [PATTERN_MODE_B]    = { 150, 2000, 20 },   /* 20 trocas = 10 ciclos = 3 s */
  [PATTERN_EMERGENCY] = { 100, 3000,  0 }
};

static const char * const s_name[] = { "IDLE", "MODE_A", "MODE_B", "EMERGENCY" };

static TaskHandle_t  s_task;
static TimerHandle_t s_buz_timer;
static TimerHandle_t s_led2_timer;

/* Estado: so se le ou escreve com o mutex tomado (outputs_lock) */
static pattern_mode_t s_mode = PATTERN_IDLE;
static bool       s_beat;           /* true = buzzer e LED 1 ligados */
static uint32_t   s_toggles;
static uint32_t   s_led2_k;
static TickType_t s_buz_due;        /* instante previsto da proxima troca do buzzer */
static TickType_t s_led2_due;
static uint16_t   s_freq = FREQ_DEFAULT;

/* ---- auxiliares ------------------------------------------------------------ */
static uint16_t tone_for(pattern_mode_t m)
{
  return (s_cfg[m].fixed_tone != 0u) ? s_cfg[m].fixed_tone : s_freq;
}

static bool led2_level(uint32_t k)
{
  uint32_t ph = k % LED2_CYCLE_TICKS;
  return (ph < LED2_BLINK_TICKS) && ((ph % 2u) == 0u);
}

/* Um aviso que chega muito antes do instante previsto veio de um timer ja parado ou
 * reiniciado (aviso atrasado): ignora-se. */
static bool stale(TickType_t now, TickType_t due, TickType_t period)
{
  return (int32_t)(now - due) < -(int32_t)(period / 2u);
}

/* ---- callbacks dos timers: so avisam a tarefa (nunca bloqueiam) ---------------- */
static void buz_cb(TimerHandle_t t)
{
  (void)t;
  if (s_task != NULL)
  {
    (void)xTaskNotify(s_task, BIT_BUZ, eSetBits);
  }
}

static void led2_cb(TimerHandle_t t)
{
  (void)t;
  if (s_task != NULL)
  {
    (void)xTaskNotify(s_task, BIT_LED2, eSetBits);
  }
}

/* ---- tratamento dos avisos (separado da tarefa para se poder testar) ----------- */
static void pattern_process(uint32_t bits)
{
  bool done = false;

  outputs_lock();
  TickType_t now = xTaskGetTickCount();

  if (s_mode != PATTERN_IDLE)
  {
    const mode_cfg_t *c = &s_cfg[s_mode];
    TickType_t half = pdMS_TO_TICKS(c->half_ms);

    if (((bits & BIT_BUZ) != 0u) && !stale(now, s_buz_due, half))
    {
      s_toggles++;
      s_beat = !s_beat;
      s_buz_due += half;                       /* instante absoluto: sem deriva */
      outputs_beat(s_beat, s_beat ? tone_for(s_mode) : 0u);

      if ((c->max_toggles != 0u) && (s_toggles >= c->max_toggles))
      {
        s_mode = PATTERN_IDLE;                 /* Modo B terminou sozinho */
        s_beat = false;
        outputs_beat(false, 0u);
        outputs_led2(false);
        done = true;
      }
    }

    if (!done && ((bits & BIT_LED2) != 0u) && !stale(now, s_led2_due, pdMS_TO_TICKS(LED2_TICK_MS)))
    {
      s_led2_k++;
      s_led2_due += pdMS_TO_TICKS(LED2_TICK_MS);
      outputs_led2(led2_level(s_led2_k));
    }
  }
  outputs_unlock();

  if (done)                                    /* fora do mutex */
  {
    (void)xTimerStop(s_buz_timer, TIMER_CMD_WAIT);
    (void)xTimerStop(s_led2_timer, TIMER_CMD_WAIT);

    app_event_t ev;
    ev.type = EV_PATTERN_DONE;
    ev.value = 0;
    ev.timestamp = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
    (void)control_post(&ev);
  }
}

static void pattern_task(void *arg)
{
  uint32_t bits;

  (void)arg;

  for (;;)
  {
    if (xTaskNotifyWait(0u, 0xFFFFFFFFu, &bits, portMAX_DELAY) == pdPASS)
    {
      pattern_process(bits);
    }
  }
}

/* ---- API --------------------------------------------------------------------- */
void pattern_start(pattern_mode_t mode)
{
  if ((mode == PATTERN_IDLE) || ((unsigned)mode >= (sizeof(s_cfg) / sizeof(s_cfg[0]))))
  {
    pattern_stop();
    return;
  }

  const mode_cfg_t *c = &s_cfg[mode];

  outputs_lock();
  TickType_t now = xTaskGetTickCount();
  s_mode = mode;
  s_toggles = 0u;
  s_beat = true;
  s_led2_k = 0u;
  s_buz_due = now + pdMS_TO_TICKS(c->half_ms);
  s_led2_due = now + pdMS_TO_TICKS(LED2_TICK_MS);
  outputs_beat(true, tone_for(mode));          /* primeira batida imediata */
  outputs_led2(true);
  outputs_unlock();

  /* Arranca (ou reinicia) os timers fora do mutex */
  (void)xTimerChangePeriod(s_buz_timer, pdMS_TO_TICKS(c->half_ms), TIMER_CMD_WAIT);
  (void)xTimerChangePeriod(s_led2_timer, pdMS_TO_TICKS(LED2_TICK_MS), TIMER_CMD_WAIT);

  log_write(LOG_BUZ, "%s START", s_name[mode]);
}

void pattern_stop(void)
{
  (void)xTimerStop(s_buz_timer, TIMER_CMD_WAIT);
  (void)xTimerStop(s_led2_timer, TIMER_CMD_WAIT);

  outputs_lock();
  bool was_active = (s_mode != PATTERN_IDLE);
  pattern_mode_t old = s_mode;
  s_mode = PATTERN_IDLE;
  s_beat = false;
  outputs_beat(false, 0u);
  outputs_led2(false);
  outputs_unlock();

  if (was_active)
  {
    log_write(LOG_BUZ, "%s STOP", s_name[old]);
  }
}

pattern_mode_t pattern_mode(void)
{
  outputs_lock();
  pattern_mode_t m = s_mode;
  outputs_unlock();
  return m;
}

const char *pattern_mode_name(pattern_mode_t mode)
{
  return ((unsigned)mode < (sizeof(s_name) / sizeof(s_name[0]))) ? s_name[mode] : "?";
}

int pattern_set_freq(uint16_t hz)
{
  if ((hz < FREQ_MIN_HZ) || (hz > FREQ_MAX_HZ) || ((hz % FREQ_STEP_HZ) != 0u))
  {
    return -1;
  }
  outputs_lock();
  s_freq = hz;                                 /* aplica-se na proxima batida */
  outputs_unlock();
  return 0;
}

uint16_t pattern_freq(void)
{
  outputs_lock();
  uint16_t f = s_freq;
  outputs_unlock();
  return f;
}

void pattern_init(void)
{
  s_buz_timer  = xTimerCreate("buz",  pdMS_TO_TICKS(500), pdTRUE, NULL, buz_cb);   /* auto-reload */
  s_led2_timer = xTimerCreate("led2", pdMS_TO_TICKS(LED2_TICK_MS), pdTRUE, NULL, led2_cb);
  configASSERT((s_buz_timer != NULL) && (s_led2_timer != NULL));

  BaseType_t ok = xTaskCreate(pattern_task, "Pattern", PATTERN_TASK_STACK, NULL, PATTERN_TASK_PRIO, &s_task);
  diag_register("Pattern", s_task);
  configASSERT(ok == pdPASS);
  (void)ok;
}
