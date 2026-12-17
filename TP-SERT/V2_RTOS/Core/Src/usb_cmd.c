/* Comandos USB (R4): ver usb_cmd.h */
#include "usb_cmd.h"

#include <stdlib.h>
#include <string.h>

#include "control.h"
#include "log.h"

#include "diag.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#define RX_QUEUE_LEN   128u
#define LINE_MAX_LEN   32u
#define USB_TASK_STACK 384    /* palavras */
#define USB_TASK_PRIO  2
#define PPM_MAX        10000L

static QueueHandle_t s_rx;
static TaskHandle_t  s_task;
static volatile uint32_t s_rx_dropped;

/* ---------- Parser (funcao pura) ---------- */

static int is_arg(const char *tok, const char *word)
{
  return (tok != NULL) && (strcmp(tok, word) == 0);
}

static parse_result_t parse_led(app_event_t *ev, event_type_t type, const char *arg)
{
  if (arg == NULL)           { return PARSE_BAD_ARG; }
  ev->type = type;
  if (is_arg(arg, "OFF"))    { ev->value = 0; return PARSE_OK; }
  if (is_arg(arg, "ON"))     { ev->value = 1; return PARSE_OK; }
  if (is_arg(arg, "AUTO"))   { ev->value = 2; return PARSE_OK; }
  return PARSE_BAD_ARG;
}

static parse_result_t parse_ppm(app_event_t *ev, event_type_t type, const char *arg)
{
  char *end = NULL;
  long v;

  if ((arg == NULL) || (arg[0] < '0') || (arg[0] > '9')) { return PARSE_BAD_ARG; }
  v = strtol(arg, &end, 10);
  if ((end == NULL) || (*end != '\0') || (v < 0) || (v > PPM_MAX)) { return PARSE_BAD_ARG; }
  ev->type  = type;
  ev->value = (int32_t)v;
  return PARSE_OK;
}

parse_result_t usb_cmd_parse(const char *line, app_event_t *ev)
{
  char buf[LINE_MAX_LEN + 1u];
  char *cmd, *arg, *extra, *save = NULL;

  if ((line == NULL) || (ev == NULL) || (strlen(line) > LINE_MAX_LEN)) { return PARSE_UNKNOWN; }
  strcpy(buf, line);

  /* separa por espacos (so maiusculas aceites: strcmp exato) */
  cmd = strtok_r(buf, " ", &save);
  if (cmd == NULL) { return PARSE_UNKNOWN; }
  arg   = strtok_r(NULL, " ", &save);
  extra = strtok_r(NULL, " ", &save);

  ev->value = 0;

  /* comandos sem argumento */
  if (is_arg(cmd, "STOP") || is_arg(cmd, "STATUS") || is_arg(cmd, "HELP") || is_arg(cmd, "STACK") ||
      is_arg(cmd, "FREQ+") || is_arg(cmd, "FREQ-"))
  {
    if ((arg != NULL) || (extra != NULL)) { return PARSE_BAD_ARG; }
    if (is_arg(cmd, "STOP"))   { ev->type = EV_CMD_STOP;   }
    if (is_arg(cmd, "STATUS")) { ev->type = EV_CMD_STATUS; }
    if (is_arg(cmd, "HELP"))   { ev->type = EV_CMD_HELP;   }
    if (is_arg(cmd, "STACK"))  { ev->type = EV_CMD_STACK;  }
    if (is_arg(cmd, "FREQ+"))  { ev->type = EV_CMD_FREQ; ev->value = +1; }
    if (is_arg(cmd, "FREQ-"))  { ev->type = EV_CMD_FREQ; ev->value = -1; }
    return PARSE_OK;
  }

  /* comandos com um argumento */
  if (is_arg(cmd, "LED1") || is_arg(cmd, "LED2") || is_arg(cmd, "BUZ") ||
      is_arg(cmd, "MODE") || is_arg(cmd, "CO2")  || is_arg(cmd, "THR"))
  {
    if (extra != NULL) { return PARSE_BAD_ARG; }

    if (is_arg(cmd, "LED1")) { return parse_led(ev, EV_CMD_LED1, arg); }
    if (is_arg(cmd, "LED2")) { return parse_led(ev, EV_CMD_LED2, arg); }
    if (is_arg(cmd, "CO2"))  { return parse_ppm(ev, EV_CMD_CO2, arg); }
    if (is_arg(cmd, "THR"))  { return parse_ppm(ev, EV_CMD_THR, arg); }

    if (is_arg(cmd, "BUZ"))
    {
      ev->type = EV_CMD_BUZ;
      if (is_arg(arg, "ON"))  { ev->value = 1; return PARSE_OK; }
      if (is_arg(arg, "OFF")) { ev->value = 0; return PARSE_OK; }
      return PARSE_BAD_ARG;
    }

    /* MODE */
    ev->type = EV_CMD_MODE;
    if (is_arg(arg, "A")) { ev->value = 0; return PARSE_OK; }
    if (is_arg(arg, "B")) { ev->value = 1; return PARSE_OK; }
    return PARSE_BAD_ARG;
  }

  return PARSE_UNKNOWN;
}

/* ---------- Recepcao ---------- */

void usb_cmd_rx_isr(const uint8_t *buf, uint32_t len)
{
  BaseType_t woken = pdFALSE;

  if ((s_rx == NULL) || (buf == NULL)) { return; }

  for (uint32_t i = 0; i < len; i++)
  {
    if (xQueueSendFromISR(s_rx, &buf[i], &woken) != pdPASS)
    {
      s_rx_dropped++;          /* so a ISR escreve neste contador */
    }
  }
  portYIELD_FROM_ISR(woken);
}

uint32_t usb_cmd_rx_dropped(void)
{
  return s_rx_dropped;
}

/* Trata uma linha completa (sem \r\n) */
static void handle_line(const char *line)
{
  app_event_t ev;

  switch (usb_cmd_parse(line, &ev))
  {
    case PARSE_OK:
      log_write(LOG_CMD, "%s", line);
      ev.timestamp = xTaskGetTickCount();
      if (control_post(&ev) == 0)
      {
        log_reply("ERR BUSY");
      }
      break;                    /* o OK / ERR da execucao vem da tarefa Control */

    case PARSE_BAD_ARG:
      log_write(LOG_ERR, "BAD_ARGUMENT");
      log_reply("ERR BAD_ARGUMENT");
      break;

    default:
      log_write(LOG_ERR, "UNKNOWN_COMMAND");
      log_reply("ERR UNKNOWN_COMMAND");
      break;
  }
}

static void usb_task(void *arg)
{
  char     line[LINE_MAX_LEN + 1u];
  uint32_t n = 0;
  int      overflow = 0;
  uint8_t  c;

  (void)arg;

  for (;;)
  {
    if (xQueueReceive(s_rx, &c, portMAX_DELAY) != pdPASS)
    {
      continue;
    }

    if (c == '\r')
    {
      continue;                          /* aceita \r\n e \n */
    }

    if (c == '\n')
    {
      if (overflow)
      {
        log_write(LOG_ERR, "LINE_TOO_LONG");
        log_reply("ERR LINE_TOO_LONG");
      }
      else if (n > 0u)
      {
        line[n] = '\0';
        handle_line(line);
      }                                  /* linha vazia: ignorada */
      n = 0;
      overflow = 0;
      continue;
    }

    if (n < LINE_MAX_LEN)
    {
      line[n++] = (char)c;
    }
    else
    {
      overflow = 1;                      /* continua a ler ate ao \n para nao perder o sincronismo */
    }
  }
}

void usb_cmd_init(void)
{
  s_rx = xQueueCreate(RX_QUEUE_LEN, sizeof(uint8_t));
  configASSERT(s_rx != NULL);

  BaseType_t ok = xTaskCreate(usb_task, "USB", USB_TASK_STACK, NULL, USB_TASK_PRIO, &s_task);
  diag_register("USB", s_task);
  configASSERT(ok == pdPASS);
  (void)ok;
}
