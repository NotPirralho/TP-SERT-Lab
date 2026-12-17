/* Diagnostico: ver diag.h */
#include "diag.h"
#include "log.h"

#define DIAG_MAX_TASKS 8

static struct
{
  const char  *name;
  TaskHandle_t task;
} s_tasks[DIAG_MAX_TASKS];
static int s_count;

void diag_register(const char *name, TaskHandle_t task)
{
  if ((s_count < DIAG_MAX_TASKS) && (task != NULL))
  {
    s_tasks[s_count].name = name;
    s_tasks[s_count].task = task;
    s_count++;
  }
}

void diag_report(void)
{
  /* "STK Pattern=123 Button=123" : duas tarefas por linha (<= 47 caracteres) */
  for (int i = 0; i < s_count; i += 2)
  {
    unsigned a = (unsigned)uxTaskGetStackHighWaterMark(s_tasks[i].task);

    if ((i + 1) < s_count)
    {
      unsigned b = (unsigned)uxTaskGetStackHighWaterMark(s_tasks[i + 1].task);
      log_reply("STK %s=%u %s=%u", s_tasks[i].name, a, s_tasks[i + 1].name, b);
    }
    else
    {
      log_reply("STK %s=%u", s_tasks[i].name, a);
    }
  }

  log_reply("HEAP free=%u min=%u", (unsigned)xPortGetFreeHeapSize(),
            (unsigned)xPortGetMinimumEverFreeHeapSize());
  log_reply("OK");
}
