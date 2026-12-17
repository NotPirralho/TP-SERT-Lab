/* CO2 simulado (comando CO2 <ppm>) e tarefa de amostragem a cada 1 s.
 * A tarefa CO2 le o valor e envia EV_CO2_SAMPLE para a tarefa Control, que decide
 * se ha emergencia (limiar e histerese). O valor partilhado e protegido por seccao critica. */
#ifndef CO2_H
#define CO2_H

#include <stdint.h>

#define CO2_SAMPLE_MS    1000u
#define CO2_DEFAULT_PPM  400

/* Cria a tarefa CO2. Chamar depois de control_init(), antes de osKernelStart(). */
void co2_init(void);

/* Valor simulado (comando CO2 <ppm>) */
void    co2_set(int32_t ppm);
int32_t co2_get(void);

#endif /* CO2_H */
