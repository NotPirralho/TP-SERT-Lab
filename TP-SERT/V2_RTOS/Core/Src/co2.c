/* CO2 simulado e amostragem a cada 1 s: ver co2.h */
#include "co2.h"
#include "control.h"

#include "diag.h"
#include "FreeRTOS.h"
#include "task.h"

#define CO2_TASK_STACK 256   /* palavras */
#define CO2_TASK_PRIO  2

static TaskHandle_t s_task;
static volatile int32_t s_ppm = CO2_DEFAULT_PPM;

void co2_set(int32_t ppm)
{
  taskENTER_CRITICAL();
  s_ppm = ppm;
  taskEXIT_CRITICAL();
}

int32_t co2_get(void)
{
  int32_t v;

  taskENTER_CRITICAL();
  v = s_ppm;
  taskEXIT_CRITICAL();
  return v;
}

static void co2_task(void *arg)
{
  TickType_t last = xTaskGetTickCount();
  app_event_t ev;

  (void)arg;

  for (;;)
  {
    vTaskDelayUntil(&last, pdMS_TO_TICKS(CO2_SAMPLE_MS));   /* periodo exato, sem deriva */

    ev.type      = EV_CO2_SAMPLE;
    ev.value     = co2_get();
    ev.timestamp = xTaskGetTickCount();
    (void)control_post(&ev);
  }
}

void co2_init(void)
{
  BaseType_t ok = xTaskCreate(co2_task, "CO2", CO2_TASK_STACK, NULL, CO2_TASK_PRIO, &s_task);
  diag_register("CO2", s_task);
  configASSERT(ok == pdPASS);
  (void)ok;
}
