/* Arbitragem: emergencia de CO2 > comandos USB > botao (tarefa Control).
 * Esta tarefa e a unica dona do estado da aplicacao (emergencia, limiar, CO2 lido):
 * os outros modulos so lhe enviam eventos pela fila q_events. */
#include "control.h"
#include "log.h"
#include "pattern.h"
#include "outputs.h"
#include "usb_cmd.h"
#include "co2.h"

#include "diag.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#define CONTROL_QUEUE_LEN   16
#define CONTROL_TASK_STACK  384   /* palavras */
#define CONTROL_TASK_PRIO   3

#define THR_DEFAULT_PPM     1000
#define THR_MIN_PPM         100   /* o limiar de saida (THR - histerese) tem de ser > 0 */
#define HYSTERESIS_PPM      100

static QueueHandle_t s_events;
static TaskHandle_t  s_task;
static volatile uint32_t s_events_lost;

/* Estado (so a tarefa Control le e escreve) */
static int  s_emergency;               /* 1 durante a emergencia de CO2 */
static int  s_thr = THR_DEFAULT_PPM;

int control_post(const app_event_t *ev)
{
  if ((s_events != NULL) && (xQueueSend(s_events, ev, 0) == pdPASS))
  {
    return 1;
  }

  taskENTER_CRITICAL();
  s_events_lost++;
  taskEXIT_CRITICAL();
  log_write(LOG_ERR, "EVENT_QUEUE_FULL");
  return 0;
}

uint32_t control_events_lost(void)
{
  return s_events_lost;
}

static const char *led_mode_name(led_mode_t m)
{
  return (m == LED_FORCE_ON) ? "ON" : ((m == LED_FORCE_OFF) ? "OFF" : "AUTO");
}

/* ---------- Emergencia ---------- */

static void emergency_enter(int32_t ppm)
{
  s_emergency = 1;

  /* A emergencia tem de se ouvir e ver: anula o mudo e os LEDs forcados */
  outputs_lock();
  outputs_set_mute(false);
  outputs_set_silenced(false);
  outputs_set_led_mode(1, LED_AUTO);
  outputs_set_led_mode(2, LED_AUTO);
  outputs_led3(true);
  outputs_unlock();

  pattern_start(PATTERN_EMERGENCY);      /* substitui o que estiver a correr */
  log_write(LOG_CO2, "ALARM_ON ppm=%ld thr=%d", (long)ppm, s_thr);
}

static void emergency_exit(int32_t ppm)
{
  s_emergency = 0;

  pattern_stop();                        /* volta a repouso; nao retoma o modo anterior */
  outputs_lock();
  outputs_set_silenced(false);
  outputs_led3(false);
  outputs_unlock();
  log_write(LOG_CO2, "ALARM_OFF ppm=%ld", (long)ppm);
}

static void on_co2_sample(int32_t ppm)
{
  if ((s_emergency == 0) && (ppm >= s_thr))
  {
    emergency_enter(ppm);
  }
  else if ((s_emergency != 0) && (ppm < (s_thr - HYSTERESIS_PPM)))
  {
    emergency_exit(ppm);
  }
}

/* ---------- Comandos ---------- */

static void cmd_led(int led, int32_t value)
{
  outputs_lock();
  outputs_set_led_mode(led, (led_mode_t)value);
  outputs_unlock();
  log_write(LOG_LED, "LED%d %s", led, led_mode_name((led_mode_t)value));
  log_reply("OK");
}

static void cmd_freq(int32_t dir)
{
  int32_t f = (int32_t)pattern_freq() + (dir * 250);

  if ((f < 0) || (pattern_set_freq((uint16_t)f) != 0))
  {
    log_write(LOG_ERR, "FREQ_LIMIT");
    log_reply("ERR FREQ_LIMIT");
    return;
  }
  log_write(LOG_BUZ, "FREQ %ld Hz", (long)f);
  log_reply("OK");
}

static void cmd_thr(int32_t ppm)
{
  if (ppm < THR_MIN_PPM)
  {
    log_write(LOG_ERR, "THR_RANGE");
    log_reply("ERR THR_RANGE");
    return;
  }
  s_thr = (int)ppm;                      /* aplica-se na proxima amostra (<= 1 s) */
  log_write(LOG_CO2, "THR=%d", s_thr);
  log_reply("OK");
}

static void cmd_help(void)
{
  log_reply("LED1|LED2 ON|OFF|AUTO  BUZ ON|OFF");
  log_reply("MODE A|B  STOP  FREQ+  FREQ-");
  log_reply("CO2 <ppm>  THR <ppm>  STATUS  HELP  STACK");
  log_reply("OK");
}

static void cmd_status(void)
{
  outputs_lock();
  led_mode_t l1 = outputs_get_led_mode(1);
  led_mode_t l2 = outputs_get_led_mode(2);
  bool muted = outputs_is_muted();
  bool silenced = outputs_is_silenced();
  outputs_unlock();

  log_reply("MODE=%s FREQ=%u BUZ=%s", pattern_mode_name(pattern_mode()),
            (unsigned)pattern_freq(), (muted || silenced) ? "OFF" : "ON");
  log_reply("LED1=%s LED2=%s LED3=%s", led_mode_name(l1), led_mode_name(l2),
            s_emergency ? "ON" : "OFF");
  log_reply("CO2=%ld THR=%d ALARM=%s", (long)co2_get(), s_thr, s_emergency ? "ON" : "OFF");
  log_reply("LOST log=%lu ev=%lu rx=%lu", (unsigned long)log_lost(),
            (unsigned long)control_events_lost(), (unsigned long)usb_cmd_rx_dropped());
  log_reply("OK");
}

/* Comandos que mexem em buzzer/LEDs/padroes: bloqueados durante a emergencia */
static int is_actuating_cmd(event_type_t t)
{
  return (t == EV_CMD_LED1) || (t == EV_CMD_LED2) || (t == EV_CMD_BUZ) ||
         (t == EV_CMD_MODE) || (t == EV_CMD_STOP) || (t == EV_CMD_FREQ);
}

static int is_button_click(event_type_t t)
{
  return (t == EV_BTN_SINGLE) || (t == EV_BTN_DOUBLE) || (t == EV_BTN_TRIPLE);
}

static void control_task(void *arg)
{
  app_event_t ev;

  (void)arg;

  for (;;)
  {
    if (xQueueReceive(s_events, &ev, portMAX_DELAY) != pdPASS)
    {
      continue;
    }

    /* 1) Arbitragem: durante a emergencia, so passam CO2, THR, STATUS, HELP e o long press.
     *    STOP, BUZ OFF, triplo clique, etc. nao terminam a emergencia. */
    if (s_emergency != 0)
    {
      if (is_actuating_cmd(ev.type) || is_button_click(ev.type))
      {
        log_write(LOG_CMD, "IGNORED (CO2 ALARM)");
        if (is_actuating_cmd(ev.type))
        {
          log_reply("ERR CO2_ALARM");
        }
        continue;
      }
      if (ev.type == EV_PATTERN_DONE)
      {
        continue;                        /* fim de um Modo B anterior a emergencia */
      }
    }

    switch (ev.type)
    {
      /* CO2 */
      case EV_CO2_SAMPLE:   on_co2_sample(ev.value); break;
      case EV_CMD_CO2:      co2_set(ev.value); log_reply("OK"); break;
      case EV_CMD_THR:      cmd_thr(ev.value);       break;

      /* botao */
      case EV_BTN_SINGLE:   pattern_start(PATTERN_MODE_A); break;   /* substitui o Modo B */
      case EV_BTN_DOUBLE:   pattern_start(PATTERN_MODE_B); break;   /* substitui o Modo A */
      case EV_BTN_TRIPLE:   pattern_stop();                break;
      case EV_BTN_LONG:
        if (s_emergency != 0)
        {
          outputs_lock();
          outputs_set_silenced(true);    /* so o buzzer; LED3 e LEDs continuam */
          outputs_unlock();
          log_write(LOG_BUZ, "SILENCED (long press)");
        }
        break;
      case EV_PATTERN_DONE: log_write(LOG_BUZ, "MODE_B END"); break;

      /* comandos USB */
      case EV_CMD_LED1:     cmd_led(1, ev.value); break;
      case EV_CMD_LED2:     cmd_led(2, ev.value); break;

      case EV_CMD_BUZ:
        outputs_lock();
        outputs_set_mute(ev.value == 0);
        outputs_unlock();
        log_write(LOG_BUZ, "%s", (ev.value != 0) ? "UNMUTE" : "MUTE");
        log_reply("OK");
        break;

      case EV_CMD_MODE:
        pattern_start((ev.value == 0) ? PATTERN_MODE_A : PATTERN_MODE_B);
        log_reply("OK");
        break;

      case EV_CMD_STOP:     pattern_stop(); log_reply("OK"); break;
      case EV_CMD_FREQ:     cmd_freq(ev.value);              break;
      case EV_CMD_STATUS:   cmd_status();                    break;
      case EV_CMD_HELP:     cmd_help();                      break;
      case EV_CMD_STACK:    diag_report();                   break;

      default:              break;
    }
  }
}

void control_init(void)
{
  s_events = xQueueCreate(CONTROL_QUEUE_LEN, sizeof(app_event_t));
  configASSERT(s_events != NULL);

  BaseType_t ok = xTaskCreate(control_task, "Control", CONTROL_TASK_STACK, NULL, CONTROL_TASK_PRIO, &s_task);
  diag_register("Control", s_task);
  configASSERT(ok == pdPASS);
  (void)ok;
}
