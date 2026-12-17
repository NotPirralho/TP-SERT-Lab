/**
 * @file    buzzer.c
 * @brief   R2: padrões do buzzer (ver buzzer.h).
 *
 * Máquina de estados (relatório):
 *
 *   OFF ──start(m)──▶ m, fase ON, next = now + on_ms
 *   m, fase ON  ──now ≥ next──▶ fase OFF, next += off_ms
 *   m, fase OFF ──now ≥ next──▶ fase ON,  next += on_ms
 *                               (Modo B: ao fim de 10 ciclos ──▶ OFF)
 *   qualquer ──stop()──▶ OFF
 */
#include "buzzer.h"
#include "app.h"
#include "log.h"
#include "main.h"
#include "tim.h"

#define TIM_COUNTER_HZ  1000000u
#define MODE_B_CYCLES   10u

typedef struct
{
  uint16_t on_ms;
  uint16_t off_ms;
} pattern_t;

static const pattern_t patterns[] =
{
  [BUZ_MODE_OFF]   = {   0,   0 },
  [BUZ_MODE_A]     = { 500, 500 },
  [BUZ_MODE_B]     = { 150, 150 },
  [BUZ_MODE_EMERG] = { 100, 100 },
};

static buz_mode_t mode;
static bool       phase_on;
static uint32_t   next_toggle;
static uint32_t   cycles_done;
static uint8_t    mute_mask;     /* BUZ_MUTE_xxx */
static uint32_t   freq_a = BUZ_FREQ_A_DEFAULT;
static uint32_t   start_count;

/* ---------------- Acesso ao PWM ---------------- */

static void pwm_tone(uint32_t freq_hz)
{
  uint32_t arr = TIM_COUNTER_HZ / freq_hz - 1u;
  __HAL_TIM_SET_AUTORELOAD(&htim3, arr);
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, (arr + 1u) / 2u);
  /* Evento de update: carrega já ARR/CCR (registos com preload) e reinicia o
   * contador → a mudança é imediata e sem um período "estragado". */
  htim3.Instance->EGR = TIM_EGR_UG;
}

static void pwm_silence(void)
{
  __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, 0);
  htim3.Instance->EGR = TIM_EGR_UG;
}

static uint32_t mode_freq(buz_mode_t m)
{
  switch (m)
  {
    case BUZ_MODE_A:     return freq_a;
    case BUZ_MODE_B:     return BUZ_FREQ_B;
    case BUZ_MODE_EMERG: return BUZ_FREQ_EMERG;
    default:             return 0;
  }
}

/* Aplica a saída física de acordo com fase e mudo. */
/* Mudo efetivo. Na emergência o BUZ OFF (USB) não conta: só o long press
 * (EMERG_ACK) a silencia. Nos modos A/B só conta o BUZ OFF. */
static bool effective_mute(void)
{
  if (mode == BUZ_MODE_EMERG)
    return (mute_mask & BUZ_MUTE_EMERG_ACK) != 0;
  return (mute_mask & BUZ_MUTE_USB) != 0;
}

static void apply_output(void)
{
  if (phase_on && !effective_mute() && mode != BUZ_MODE_OFF)
    pwm_tone(mode_freq(mode));   /* freq_a lida aqui → FREQ± vale no ciclo seguinte */
  else
    pwm_silence();
}

/* ---------------- API ---------------- */

void buzzer_init(void)
{
  mode     = BUZ_MODE_OFF;
  phase_on = false;
  mute_mask = 0;
  pwm_silence();
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
}

void buzzer_start(buz_mode_t m, uint32_t now)
{
  if (m == BUZ_MODE_OFF)
  {
    buzzer_stop();
    return;
  }

  mode        = m;
  phase_on    = true;
  cycles_done = 0;
  next_toggle = now + patterns[m].on_ms;
  start_count++;
  apply_output();

  /* TP2 alterna no arranque do PWM: com TP1 (ISR do botão) dá a latência
   * botão → buzzer no analisador lógico. */
  HAL_GPIO_TogglePin(TP2_GPIO_Port, TP2_Pin);

  if (m == BUZ_MODE_A)
    log_printf(LOG_BUZ, "START MODE_A %luHz%s", (unsigned long)freq_a, effective_mute() ? " (muted)" : "");
  else
    log_printf(LOG_BUZ, "START %s%s", buzzer_mode_name(m), effective_mute() ? " (muted)" : "");
}

void buzzer_stop(void)
{
  if (mode == BUZ_MODE_OFF)
    return;
  log_printf(LOG_BUZ, "STOP %s", buzzer_mode_name(mode));
  mode     = BUZ_MODE_OFF;
  phase_on = false;
  apply_output();
}

void buzzer_update(uint32_t now)
{
  if (mode == BUZ_MODE_OFF)
    return;
  if (!time_reached(now, next_toggle))
    return;

  const pattern_t *p = &patterns[mode];

  if (phase_on)
  {
    phase_on     = false;
    next_toggle += p->off_ms;          /* prazo absoluto: sem deriva */

    if (mode == BUZ_MODE_B && ++cycles_done >= MODE_B_CYCLES)
    {
      log_printf(LOG_BUZ, "MODE_B_END (%u cycles)", (unsigned)MODE_B_CYCLES);
      mode = BUZ_MODE_OFF;
    }
  }
  else
  {
    phase_on     = true;
    next_toggle += p->on_ms;
  }
  apply_output();
}

void buzzer_set_mute(uint8_t reason, bool on)
{
  uint8_t old = mute_mask;
  if (on)
    mute_mask |= reason;
  else
    mute_mask &= (uint8_t)~reason;
  if (mute_mask == old)
    return;

  apply_output();
  log_printf(LOG_BUZ, "MUTE %s (%s)", on ? "ON" : "OFF",
             reason == BUZ_MUTE_USB ? "USB" : "EMERG_ACK");
}

bool buzzer_is_muted(void)              { return effective_mute(); }
bool buzzer_mute_reason(uint8_t reason) { return (mute_mask & reason) != 0; }

bool buzzer_freq_a_step(int dir)
{
  int32_t f = (int32_t)freq_a + dir * (int32_t)BUZ_FREQ_A_STEP;
  if (f < (int32_t)BUZ_FREQ_A_MIN || f > (int32_t)BUZ_FREQ_A_MAX)
    return false;
  freq_a = (uint32_t)f;
  log_printf(LOG_BUZ, "FREQ_A %luHz", (unsigned long)freq_a);
  return true;
}

uint32_t   buzzer_freq_a(void)      { return freq_a; }
buz_mode_t buzzer_mode(void)        { return mode; }
bool       buzzer_is_active(void)   { return mode != BUZ_MODE_OFF; }
bool       buzzer_phase_on(void)    { return phase_on; }
uint32_t   buzzer_start_count(void) { return start_count; }

const char *buzzer_mode_name(buz_mode_t m)
{
  switch (m)
  {
    case BUZ_MODE_A:     return "MODE_A";
    case BUZ_MODE_B:     return "MODE_B";
    case BUZ_MODE_EMERG: return "EMERGENCY";
    default:             return "OFF";
  }
}
