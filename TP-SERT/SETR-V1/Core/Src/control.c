/**
 * @file    control.c
 * @brief   Arbitragem entre emergência de CO2, comandos USB e botão.
 *
 * Regras (secção 4 do enunciado):
 *  - Emergência: interrompe A/B e impõe o padrão de emergência. STOP, MODE,
 *    BUZ OFF e triplo clique NÃO a terminam. Só o long press silencia o
 *    buzzer; o LED3 fica aceso até o CO2 descer abaixo do limiar de saída.
 *  - No fim da emergência volta ao repouso (não retoma o modo anterior).
 *  - Todas as decisões ficam registadas no log.
 *
 * Os comandos USB (cmd.c) chamam control_request_xxx(), tal como o botão.
 */
#include "control.h"
#include "button.h"
#include "buzzer.h"
#include "leds.h"
#include "log.h"
#include "meas.h"

static bool emergency;

void control_init(void)
{
  emergency = false;
}

bool control_in_emergency(void)
{
  return emergency;
}

static bool blocked_by_emergency(ctrl_src_t src, const char *what)
{
  if (!emergency)
    return false;
  log_printf(src == SRC_USB ? LOG_CMD : LOG_BTN, "IGNORED %s (CO2 ALARM)", what);
  return true;
}

bool control_request_mode_a(ctrl_src_t src, uint32_t now)
{
  if (blocked_by_emergency(src, "MODE_A"))
    return false;
  buzzer_start(BUZ_MODE_A, now);    /* se B estiver ativo, substitui-o */
  return true;
}

bool control_request_mode_b(ctrl_src_t src, uint32_t now)
{
  if (blocked_by_emergency(src, "MODE_B"))
    return false;
  buzzer_start(BUZ_MODE_B, now);    /* se A estiver ativo, substitui-o */
  return true;
}

bool control_request_stop(ctrl_src_t src)
{
  if (blocked_by_emergency(src, "STOP"))
    return false;
  buzzer_stop();
  return true;
}

bool control_request_buzzer_enable(bool enable)
{
  if (!enable && blocked_by_emergency(SRC_USB, "BUZ_OFF"))
    return false;
  /* BUZ ON é sempre aceite (só retira o mudo do USB). */
  buzzer_set_mute(BUZ_MUTE_USB, !enable);
  return true;
}

void control_set_emergency(bool on, uint32_t now)
{
  if (on == emergency)
    return;
  emergency = on;

  if (on)
  {
    buzzer_set_mute(BUZ_MUTE_EMERG_ACK, false);   /* nova emergência volta a tocar */
    buzzer_start(BUZ_MODE_EMERG, now);
    leds_set_emergency(true);
  }
  else
  {
    buzzer_stop();                                 /* volta ao repouso */
    buzzer_set_mute(BUZ_MUTE_EMERG_ACK, false);
    leds_set_emergency(false);
  }
}

void control_update(uint32_t now)
{
  btn_event_t e;
  while ((e = button_get_event()) != BTN_EVT_NONE)
  {
    switch (e)
    {
      /* Latência botão → buzzer: do último flanco (ISR) ao arranque do PWM,
       * que acontece dentro de control_request_mode_x(). */
      case BTN_EVT_SINGLE:
        if (control_request_mode_a(SRC_BUTTON, now))
          meas_add_since(MEAS_BTN_BUZ, button_last_edge_cycles());
        break;
      case BTN_EVT_DOUBLE:
        if (control_request_mode_b(SRC_BUTTON, now))
          meas_add_since(MEAS_BTN_BUZ, button_last_edge_cycles());
        break;
      case BTN_EVT_TRIPLE: control_request_stop(SRC_BUTTON);        break;

      case BTN_EVT_LONG_PRESS:
        if (emergency)
          buzzer_set_mute(BUZ_MUTE_EMERG_ACK, true);  /* só o buzzer; LED3 fica */
        else
          log_printf(LOG_BTN, "LONG_PRESS no effect (no CO2 alarm)");
        break;

      default:
        break;
    }
  }
}
