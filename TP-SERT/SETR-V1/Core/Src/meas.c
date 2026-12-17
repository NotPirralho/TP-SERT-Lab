/**
 * @file    meas.c
 * @brief   Medições com DWT (ver meas.h).
 */
#include "meas.h"
#include "app.h"
#include "log.h"
#include "main.h"

typedef struct
{
  uint32_t n;
  uint32_t min;
  uint32_t max;
  uint64_t sum;      /* µs   */
  uint64_t sumsq;    /* µs²  */
} stat_t;

static stat_t   stats[MEAS_COUNT];
static uint32_t cyc_per_us;

static const char *const names[MEAS_COUNT] =
{
  [MEAS_BTN_BUZ]  = "BTN_BUZ",
  [MEAS_USB_LED]  = "USB_LED",
  [MEAS_LED1_PER] = "LED1_PERIOD",
};

/* USB → LED: instante de receção pendente por LED (0 = não armado) */
static uint32_t usb_led_pending[LED_ID_COUNT];

void meas_init(void)
{
  cyc_per_us = SystemCoreClock / 1000000u;   /* 168 */
  meas_reset();
}

void meas_reset(void)
{
  for (int i = 0; i < MEAS_COUNT; i++)
  {
    stats[i].n     = 0;
    stats[i].min   = UINT32_MAX;
    stats[i].max   = 0;
    stats[i].sum   = 0;
    stats[i].sumsq = 0;
  }
  meas_usb_led_disarm_all();
}

void meas_add_us(meas_id_t id, uint32_t us)
{
  stat_t *s = &stats[id];
  s->n++;
  if (us < s->min) s->min = us;
  if (us > s->max) s->max = us;
  s->sum   += us;
  s->sumsq += (uint64_t)us * us;
}

void meas_add_since(meas_id_t id, uint32_t start_cyc)
{
  uint32_t dt = meas_cycles() - start_cyc;     /* correto mesmo com wrap */
  meas_add_us(id, dt / cyc_per_us);
}

void meas_usb_led_arm(led_id_t led, uint32_t rx_cyc)
{
  if (led < LED_ID_COUNT && rx_cyc != 0)
    usb_led_pending[led] = rx_cyc;
}

void meas_usb_led_written(led_id_t led)
{
  if (led < LED_ID_COUNT && usb_led_pending[led] != 0)
  {
    meas_add_since(MEAS_USB_LED, usb_led_pending[led]);
    usb_led_pending[led] = 0;
  }
}

void meas_usb_led_disarm_all(void)
{
  for (int i = 0; i < LED_ID_COUNT; i++)
    usb_led_pending[i] = 0;
}

/* Raiz quadrada inteira (evita float no printf do newlib-nano) */
static uint64_t isqrt64(uint64_t v)
{
  uint64_t r = 0, bit = (uint64_t)1 << 62;
  while (bit > v) bit >>= 2;
  while (bit)
  {
    if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
    else              { r >>= 1; }
    bit >>= 2;
  }
  return r;
}

void meas_report(void)
{
  for (int i = 0; i < MEAS_COUNT; i++)
  {
    const stat_t *s = &stats[i];
    if (s->n == 0)
    {
      log_reply("MEAS %s n=0", names[i]);
      continue;
    }
    uint64_t mean = s->sum / s->n;
    uint64_t var  = s->sumsq / s->n - mean * mean;   /* E[x²] − E[x]² */
    log_reply("MEAS %s n=%lu min=%luus avg=%luus max=%luus sd=%luus",
              names[i], (unsigned long)s->n, (unsigned long)s->min,
              (unsigned long)mean, (unsigned long)s->max,
              (unsigned long)isqrt64(var));
  }

  /* Jitter: erro máximo face a 1,0 s */
  const stat_t *p = &stats[MEAS_LED1_PER];
  if (p->n > 0)
  {
    uint32_t e_lo = (p->min < 1000000u) ? 1000000u - p->min : 0;
    uint32_t e_hi = (p->max > 1000000u) ? p->max - 1000000u : 0;
    log_reply("MEAS LED1_PERIOD max_err=%luus", (unsigned long)(e_lo > e_hi ? e_lo : e_hi));
  }

  log_reply("MEAS CPU loops/s=%lu ref=%lu load=%lu.%lu%%",
            (unsigned long)app_loops_per_sec(),
            (unsigned long)app_loops_ref(),
            (unsigned long)(app_cpu_load_permille() / 10),
            (unsigned long)(app_cpu_load_permille() % 10));
}
