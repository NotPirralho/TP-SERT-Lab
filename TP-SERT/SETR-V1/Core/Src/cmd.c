/**
 * @file    cmd.c
 * @brief   R4: interpretação dos comandos USB.
 *
 * Protocolo: texto ASCII, um comando por linha (terminado em '\n'), em
 * maiúsculas. Cada comando recebe exatamente uma resposta final:
 *     OK
 *     ERR <motivo>
 * (STATUS e HELP enviam linhas de informação antes do OK.)
 *
 * Cada comando gera também uma linha de log "CMD <comando> -> OK|ERR ...".
 * As mudanças de modo passam SEMPRE pelo control.c (arbitragem): se a
 * emergência de CO2 as bloquear, a resposta é "ERR CO2_ALARM" e o control
 * regista "CMD IGNORED ... (CO2 ALARM)".
 */
#include "cmd.h"
#include "usb_comm.h"
#include "log.h"
#include "app.h"
#include "main.h"
#include "button.h"
#include "buzzer.h"
#include "leds.h"
#include "co2.h"
#include "control.h"
#include "meas.h"
#include <string.h>
#include <stdlib.h>

#define CO2_INJECT_MAX  10000u

/* Resultado de um comando: NULL = OK, senão o motivo do ERR */
typedef const char *cmd_result_t;
#define CMD_OK  ((cmd_result_t)0)

typedef struct
{
  const char   *name;                       /* palavra inicial do comando */
  cmd_result_t (*fn)(const char *arg, uint32_t now);
} cmd_entry_t;

/* ---------------- Utilitários de parse ---------------- */

/* Converte um inteiro decimal sem sinal; false se vazio ou com lixo. */
static bool parse_uint(const char *s, uint32_t *out)
{
  if (s == NULL || *s < '0' || *s > '9')
    return false;
  char *end;
  unsigned long v = strtoul(s, &end, 10);
  if (*end != '\0' || v > 0xFFFFFFFFul)
    return false;
  *out = (uint32_t)v;
  return true;
}

/* ---------------- Comandos ---------------- */

static cmd_result_t cmd_led(led_id_t led, const char *arg)
{
  led_mode_t m;
  if (arg == NULL)                   return "MISSING_ARG";
  if (strcmp(arg, "ON") == 0)        m = LED_MODE_ON;
  else if (strcmp(arg, "OFF") == 0)  m = LED_MODE_OFF;
  else if (strcmp(arg, "AUTO") == 0) m = LED_MODE_AUTO;
  else                               return "BAD_ARG";

  /* Latência USB → LED: só ON/OFF (o AUTO não tem um nível definido).
   * Fecha-se quando o leds.c escrever no GPIO (na mesma volta do loop). */
  if (m != LED_MODE_AUTO)
    meas_usb_led_arm(led, usb_comm_line_rx_cycles());
  leds_set_mode(led, m);
  return CMD_OK;
}

static cmd_result_t cmd_led1(const char *arg, uint32_t now) { (void)now; return cmd_led(LED_ID_1, arg); }
static cmd_result_t cmd_led2(const char *arg, uint32_t now) { (void)now; return cmd_led(LED_ID_2, arg); }

static cmd_result_t cmd_buz(const char *arg, uint32_t now)
{
  (void)now;
  bool enable;
  if (arg == NULL)                  return "MISSING_ARG";
  if (strcmp(arg, "ON") == 0)       enable = true;
  else if (strcmp(arg, "OFF") == 0) enable = false;
  else                              return "BAD_ARG";
  return control_request_buzzer_enable(enable) ? CMD_OK : "CO2_ALARM";
}

static cmd_result_t cmd_mode(const char *arg, uint32_t now)
{
  bool ok;
  if (arg == NULL)                return "MISSING_ARG";
  if (strcmp(arg, "A") == 0)      ok = control_request_mode_a(SRC_USB, now);
  else if (strcmp(arg, "B") == 0) ok = control_request_mode_b(SRC_USB, now);
  else                            return "BAD_ARG";
  return ok ? CMD_OK : "CO2_ALARM";
}

static cmd_result_t cmd_stop(const char *arg, uint32_t now)
{
  (void)now;
  if (arg != NULL) return "UNEXPECTED_ARG";
  return control_request_stop(SRC_USB) ? CMD_OK : "CO2_ALARM";
}

static cmd_result_t cmd_freq_up(const char *arg, uint32_t now)
{
  (void)now;
  if (arg != NULL) return "UNEXPECTED_ARG";
  return buzzer_freq_a_step(+1) ? CMD_OK : "FREQ_AT_MAX";
}

static cmd_result_t cmd_freq_down(const char *arg, uint32_t now)
{
  (void)now;
  if (arg != NULL) return "UNEXPECTED_ARG";
  return buzzer_freq_a_step(-1) ? CMD_OK : "FREQ_AT_MIN";
}

static cmd_result_t cmd_co2(const char *arg, uint32_t now)
{
  uint32_t v;
  if (arg == NULL)              return "MISSING_ARG";
  if (strcmp(arg, "ADC") == 0)  { co2_use_adc(); return CMD_OK; }  /* extra */
  if (!parse_uint(arg, &v))     return "BAD_NUMBER";
  if (v > CO2_INJECT_MAX)       return "OUT_OF_RANGE";
  co2_inject(v, now);
  return CMD_OK;
}

static cmd_result_t cmd_thr(const char *arg, uint32_t now)
{
  uint32_t v;
  if (arg == NULL)          return "MISSING_ARG";
  if (!parse_uint(arg, &v)) return "BAD_NUMBER";
  return co2_set_threshold(v, now) ? CMD_OK : "OUT_OF_RANGE";
}

static cmd_result_t cmd_status(const char *arg, uint32_t now)
{
  (void)now;
  if (arg != NULL) return "UNEXPECTED_ARG";

  log_reply("STATUS mode=%s freqA=%luHz muted=%s",
            buzzer_mode_name(buzzer_mode()),
            (unsigned long)buzzer_freq_a(),
            buzzer_is_muted() ? "YES" : "NO");
  log_reply("STATUS LED1=%s(%s) LED2=%s(%s) LED3=%s",
            leds_mode_name(leds_get_mode(LED_ID_1)), leds_is_on(LED_ID_1) ? "on" : "off",
            leds_mode_name(leds_get_mode(LED_ID_2)), leds_is_on(LED_ID_2) ? "on" : "off",
            leds_emergency_is_on() ? "on" : "off");
  log_reply("STATUS CO2=%luppm src=%s thr=%luppm alarm=%s",
            (unsigned long)co2_ppm(),
            co2_source() == CO2_SRC_ADC ? "ADC" : "CMD",
            (unsigned long)co2_threshold(),
            co2_alarm() ? "ON" : "OFF");
  log_reply("STATUS log_lost=%lu rx_ovf=%lu presses=%lu btn_evt_lost=%lu",
            (unsigned long)log_lost_count(),
            (unsigned long)usb_comm_rx_overflows(),
            (unsigned long)button_press_count(),
            (unsigned long)button_events_lost());
  log_reply("STATUS uptime=%lums loops/s=%lu",
            (unsigned long)HAL_GetTick(),
            (unsigned long)app_loops_per_sec());
  return CMD_OK;
}

static cmd_result_t cmd_meas(const char *arg, uint32_t now)
{
  (void)now;
  if (arg == NULL)                 meas_report();
  else if (strcmp(arg, "RESET") == 0) meas_reset();
  else                             return "BAD_ARG";
  return CMD_OK;
}

static cmd_result_t cmd_help(const char *arg, uint32_t now)
{
  (void)now;
  if (arg != NULL) return "UNEXPECTED_ARG";
  log_reply("LED1 ON|OFF|AUTO   LED2 ON|OFF|AUTO   BUZ ON|OFF");
  log_reply("MODE A|B   STOP   FREQ+   FREQ-");
  log_reply("CO2 <ppm>|ADC   THR <ppm>   STATUS   HELP   MEAS [RESET]");
  return CMD_OK;
}

static const cmd_entry_t commands[] =
{
  { "LED1",   cmd_led1      },
  { "LED2",   cmd_led2      },
  { "BUZ",    cmd_buz       },
  { "MODE",   cmd_mode      },
  { "STOP",   cmd_stop      },
  { "FREQ+",  cmd_freq_up   },
  { "FREQ-",  cmd_freq_down },
  { "CO2",    cmd_co2       },
  { "THR",    cmd_thr       },
  { "STATUS", cmd_status    },
  { "HELP",   cmd_help      },
  { "MEAS",   cmd_meas      },   /* extra: medições da secção 6 */
};

/* ---------------- Despacho ---------------- */

static void cmd_execute(char *line, uint32_t now)
{
  /* Retira espaços no fim */
  size_t len = strlen(line);
  while (len > 0 && line[len - 1] == ' ')
    line[--len] = '\0';

  /* Separa "NOME ARG" (o argumento é o resto da linha) */
  char *arg = strchr(line, ' ');
  if (arg != NULL)
  {
    *arg++ = '\0';
    while (*arg == ' ')
      arg++;
    if (*arg == '\0')
      arg = NULL;
  }

  cmd_result_t res = "UNKNOWN_CMD";
  for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++)
  {
    if (strcmp(line, commands[i].name) == 0)
    {
      res = commands[i].fn(arg, now);
      break;
    }
  }

  if (res == CMD_OK)
  {
    log_printf(LOG_CMD, "%s%s%s -> OK", line, arg ? " " : "", arg ? arg : "");
    log_reply("OK");
  }
  else
  {
    log_printf(LOG_CMD, "%s%s%s -> ERR %s", line, arg ? " " : "", arg ? arg : "", res);
    log_reply("ERR %s", res);
  }
}

void cmd_update(uint32_t now)
{
  char line[USB_LINE_MAX + 1];

  switch (usb_comm_readline(line, sizeof line))
  {
    case USB_LINE_OK:
      cmd_execute(line, now);
      break;

    case USB_LINE_TOO_LONG:
      log_printf(LOG_ERR, "CMD LINE_TOO_LONG");
      log_reply("ERR LINE_TOO_LONG");
      break;

    case USB_LINE_NONE:
    default:
      break;
  }
}
