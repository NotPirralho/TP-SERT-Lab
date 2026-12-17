/* Log de eventos e respostas USB (tarefa Log, fila q_log, contagem de perdas) */
#include "log.h"

#include <stdio.h>
#include <stdarg.h>

#include "diag.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#include "usb_device.h"
#include "usbd_cdc_if.h"

#define LOG_QUEUE_LEN      16   /* linhas em espera                        */
#define LOG_TEXT_MAX       48   /* tamanho maximo da mensagem              */
#define LOG_LINE_MAX       80   /* "[ms] CAT " + mensagem + "\r\n"         */
#define LOG_TX_TIMEOUT_MS  50   /* espera maxima pelo fim de um envio USB  */
#define LOG_TASK_STACK     384  /* palavras (4 bytes)                      */
#define LOG_TASK_PRIO      1    /* a mais baixa das tarefas da aplicacao   */

typedef struct
{
  uint32_t ts;                  /* ms desde o arranque */
  uint8_t  is_reply;            /* 1 = resposta sem prefixo */
  uint8_t  cat;
  char     text[LOG_TEXT_MAX];
} log_item_t;

static const char * const s_cat_name[] = { "BTN", "BUZ", "LED", "CO2", "CMD", "ERR" };

static QueueHandle_t s_queue;
static TaskHandle_t  s_task;
static volatile uint32_t s_lost;
static uint8_t s_tx_buf[LOG_LINE_MAX];   /* so a tarefa Log o usa */

extern USBD_HandleTypeDef hUsbDeviceFS;

static void count_lost(void)
{
  taskENTER_CRITICAL();   /* secao critica curta: varias tarefas incrementam */
  s_lost++;
  taskEXIT_CRITICAL();
}

static void enqueue(const log_item_t *it)
{
  if ((s_queue == NULL) || (xQueueSend(s_queue, it, 0) != pdPASS))
  {
    count_lost();         /* fila cheia: descartar e contar, nunca bloquear */
  }
}

void log_write(log_cat_t cat, const char *fmt, ...)
{
  log_item_t it;
  va_list args;

  it.ts = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
  it.is_reply = 0;
  it.cat = (uint8_t)cat;

  va_start(args, fmt);
  vsnprintf(it.text, sizeof(it.text), fmt, args);
  va_end(args);

  enqueue(&it);
}

void log_reply(const char *fmt, ...)
{
  log_item_t it;
  va_list args;

  it.ts = 0;
  it.is_reply = 1;
  it.cat = 0;

  va_start(args, fmt);
  vsnprintf(it.text, sizeof(it.text), fmt, args);
  va_end(args);

  enqueue(&it);
}

uint32_t log_lost(void)
{
  return s_lost;
}

void log_tx_complete_isr(void)
{
  BaseType_t woken = pdFALSE;

  if (s_task != NULL)
  {
    vTaskNotifyGiveFromISR(s_task, &woken);
    portYIELD_FROM_ISR(woken);
  }
}

static void log_task(void *arg)
{
  log_item_t it;
  int len;

  (void)arg;

  for (;;)
  {
    /* Dorme ate haver uma linha; nao ocupa CPU enquanto espera */
    if (xQueueReceive(s_queue, &it, portMAX_DELAY) != pdPASS)
    {
      continue;
    }

    if (it.is_reply)
    {
      len = snprintf((char *)s_tx_buf, sizeof(s_tx_buf), "%s\r\n", it.text);
    }
    else
    {
      const char *name = (it.cat < (sizeof(s_cat_name) / sizeof(s_cat_name[0]))) ? s_cat_name[it.cat] : "???";
      len = snprintf((char *)s_tx_buf, sizeof(s_tx_buf), "[%6lu] %s %s\r\n",
                     (unsigned long)it.ts, name, it.text);
    }

    if (len <= 0)
    {
      continue;
    }
    if (len >= (int)sizeof(s_tx_buf))
    {
      len = (int)sizeof(s_tx_buf) - 1;
    }

    /* Sem PC ligado (porta nao configurada) nao ha para quem enviar */
    if (hUsbDeviceFS.dev_state != USBD_STATE_CONFIGURED)
    {
      count_lost();
      continue;
    }

    (void)ulTaskNotifyTake(pdTRUE, 0);   /* limpa avisos antigos */

    if (CDC_Transmit_FS(s_tx_buf, (uint16_t)len) != USBD_OK)
    {
      count_lost();                      /* USB ocupado */
      continue;
    }

    /* Espera pelo aviso da interrupcao (nada de polling) */
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(LOG_TX_TIMEOUT_MS)) == 0)
    {
      count_lost();                      /* o PC deixou de ler */
    }
  }
}

void log_init(void)
{
  s_queue = xQueueCreate(LOG_QUEUE_LEN, sizeof(log_item_t));
  configASSERT(s_queue != NULL);

  BaseType_t ok = xTaskCreate(log_task, "Log", LOG_TASK_STACK, NULL, LOG_TASK_PRIO, &s_task);
  diag_register("Log", s_task);
  configASSERT(ok == pdPASS);
  (void)ok;
}
