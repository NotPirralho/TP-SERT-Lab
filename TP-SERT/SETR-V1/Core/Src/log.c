/**
 * @file    log.c
 * @brief   Log de eventos não bloqueante (ver log.h).
 */
#include "log.h"
#include "usb_comm.h"
#include "main.h"     /* HAL_GetTick() */
#include <stdio.h>
#include <stdarg.h>

static uint32_t lost_lines;

/* Acrescenta "\r\n" (com truncatura segura) e entrega ao transporte. */
static void emit(char *line, int n)
{
  if (n < 0)
    n = 0;
  if (n > LOG_LINE_MAX - 3)
    n = LOG_LINE_MAX - 3;         /* linha truncada se for demasiado longa */
  line[n++] = '\r';
  line[n++] = '\n';

  if (!usb_comm_write(line, (uint32_t)n))
    lost_lines++;                 /* não cabe: descarta e conta */
}

void log_printf(const char *cat, const char *fmt, ...)
{
  char line[LOG_LINE_MAX];
  int n = snprintf(line, sizeof line, "[%6lu] %s ",
                   (unsigned long)HAL_GetTick(), cat);
  if (n < 0 || n >= (int)sizeof line)
    n = sizeof line - 1;

  va_list ap;
  va_start(ap, fmt);
  int m = vsnprintf(&line[n], sizeof line - (size_t)n, fmt, ap);
  va_end(ap);
  if (m > 0)
    n += m;

  emit(line, n);
}

void log_reply(const char *fmt, ...)
{
  char line[LOG_LINE_MAX];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(line, sizeof line, fmt, ap);
  va_end(ap);

  emit(line, n);
}

uint32_t log_lost_count(void)
{
  return lost_lines;
}
