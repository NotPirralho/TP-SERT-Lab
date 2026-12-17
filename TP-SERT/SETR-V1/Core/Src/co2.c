/**
 * @file    co2.c
 * @brief   R4: monitorização de CO2 (ver co2.h).
 *
 * Leitura do ADC não bloqueante, em dois tempos:
 *   1) no instante de amostragem: HAL_ADC_Start() e marca "conversão pendente";
 *   2) nas voltas seguintes do loop: se a flag EOC estiver ativa, lê o valor.
 * Assim nunca se usa HAL_ADC_PollForConversion() com espera.
 *
 * Máquina de estados do alarme (relatório):
 *   NORMAL ──ppm ≥ thr──▶ ALARM      (log CO2 ALARM_ON, emergência ligada)
 *   ALARM  ──ppm < thr − 100──▶ NORMAL (log CO2 ALARM_OFF, emergência desligada)
 */
#include "co2.h"
#include "app.h"
#include "control.h"
#include "log.h"
#include "adc.h"

static co2_src_t source;
static uint32_t  ppm;
static uint32_t  threshold;
static bool      alarm;

static uint32_t  next_sample;
static bool      adc_pending;

static uint32_t adc_to_ppm(uint32_t raw)
{
  return CO2_PPM_MIN + (raw * (CO2_PPM_MAX - CO2_PPM_MIN)) / 4095u;
}

/* Avalia o alarme com histerese para o valor atual. */
static void evaluate(uint32_t now)
{
  if (!alarm && ppm >= threshold)
  {
    alarm = true;
    log_printf(LOG_CO2, "ALARM_ON %luppm (thr=%lu)",
               (unsigned long)ppm, (unsigned long)threshold);
    control_set_emergency(true, now);
  }
  else if (alarm && ppm + CO2_HYSTERESIS < threshold)   /* ppm < thr − 100 */
  {
    alarm = false;
    log_printf(LOG_CO2, "ALARM_OFF %luppm (thr=%lu)",
               (unsigned long)ppm, (unsigned long)threshold);
    control_set_emergency(false, now);
  }
}

void co2_init(void)
{
  source      = CO2_DEFAULT_SOURCE;
  ppm         = CO2_PPM_MIN;
  threshold   = CO2_THR_DEFAULT;
  alarm       = false;
  adc_pending = false;
  next_sample = HAL_GetTick() + CO2_SAMPLE_PERIOD_MS;
}

void co2_update(uint32_t now)
{
  /* 2) Conversão terminada? (só se foi pedida) */
  if (adc_pending && __HAL_ADC_GET_FLAG(&hadc1, ADC_FLAG_EOC))
  {
    adc_pending = false;
    uint32_t raw = HAL_ADC_GetValue(&hadc1);     /* também limpa a flag EOC */
    if (source == CO2_SRC_ADC)
    {
      ppm = adc_to_ppm(raw);
      evaluate(now);
    }
  }

  /* 1) Instante de amostragem (período de 1 s, sem deriva) */
  if (time_reached(now, next_sample))
  {
    next_sample += CO2_SAMPLE_PERIOD_MS;

    if (source == CO2_SRC_ADC)
    {
      if (HAL_ADC_Start(&hadc1) == HAL_OK)
        adc_pending = true;
    }
    else
    {
      evaluate(now);                             /* valor simulado mantém-se */
    }
  }
}

void co2_inject(uint32_t value, uint32_t now)
{
  source = CO2_SRC_CMD;
  ppm    = value;
  log_printf(LOG_CO2, "SIM %luppm", (unsigned long)value);
  evaluate(now);                                 /* efeito imediato */
}

void co2_use_adc(void)
{
  source = CO2_SRC_ADC;
  log_printf(LOG_CO2, "SOURCE ADC");
}

bool co2_set_threshold(uint32_t thr, uint32_t now)
{
  if (thr < CO2_PPM_MIN || thr > CO2_PPM_MAX)
    return false;
  threshold = thr;
  log_printf(LOG_CO2, "THR %luppm", (unsigned long)thr);
  evaluate(now);
  return true;
}

uint32_t  co2_ppm(void)       { return ppm; }
uint32_t  co2_threshold(void) { return threshold; }
bool      co2_alarm(void)     { return alarm; }
co2_src_t co2_source(void)    { return source; }
