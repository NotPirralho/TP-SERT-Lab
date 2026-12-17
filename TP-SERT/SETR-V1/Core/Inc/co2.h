/**
 * @file    co2.h
 * @brief   R4: monitorização de CO2 (simulado) com histerese.
 *
 * Fontes:
 *   - ADC (potenciómetro em PA0): 0–3,3 V → 400–5000 ppm, amostrado a cada 1 s.
 *   - Comando "CO2 <ppm>": injeta um valor. A partir daí a fonte passa a ser
 *     a simulada e o ADC é ignorado, até receber "CO2 ADC" (comando extra).
 *
 * Emergência: entra com ppm ≥ limiar; sai com ppm < limiar − 100.
 */
#ifndef CO2_H
#define CO2_H

#include <stdint.h>
#include <stdbool.h>

#define CO2_PPM_MIN            400u
#define CO2_PPM_MAX            5000u
#define CO2_THR_DEFAULT        1000u
#define CO2_HYSTERESIS         100u
#define CO2_SAMPLE_PERIOD_MS   1000u

/* Fonte no arranque. Se não houver potenciómetro ligado ao PA0, a entrada
 * fica a flutuar e pode gerar alarmes falsos: nesse caso usar CO2_SRC_CMD. */
#define CO2_DEFAULT_SOURCE     CO2_SRC_ADC

typedef enum { CO2_SRC_ADC = 0, CO2_SRC_CMD } co2_src_t;

void      co2_init(void);
void      co2_update(uint32_t now);

void      co2_inject(uint32_t ppm, uint32_t now);  /* comando CO2 <ppm> */
void      co2_use_adc(void);                       /* comando CO2 ADC */
bool      co2_set_threshold(uint32_t thr, uint32_t now);

uint32_t  co2_ppm(void);
uint32_t  co2_threshold(void);
bool      co2_alarm(void);
co2_src_t co2_source(void);

#endif /* CO2_H */
