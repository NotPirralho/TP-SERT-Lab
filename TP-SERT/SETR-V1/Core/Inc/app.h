/**
 * @file    app.h
 * @brief   V1 Bare Metal: super-loop e base de tempo.
 *
 * Base de tempo: HAL_GetTick() (1 ms, gerado pelo TIM1, que é o timebase do
 * HAL). Todos os módulos trabalham com prazos absolutos:
 *     if (time_reached(now, next)) { next += PERIODO; ... }
 * Somar o período ao prazo anterior (e não a "now") evita acumular deriva.
 */
#ifndef APP_H
#define APP_H

#include <stdint.h>
#include <stdbool.h>

/* true quando now >= deadline, correto mesmo com overflow do contador
 * (o HAL_GetTick dá a volta ao fim de ~49 dias). */
static inline bool time_reached(uint32_t now, uint32_t deadline)
{
  return (int32_t)(now - deadline) >= 0;
}

void     app_init(void);   /* chamar uma vez, depois dos MX_xxx_Init() */
void     app_step(void);   /* chamar em cada volta do while(1) */

/* Medição de carga de CPU (contador no super-loop) */
uint32_t app_loops_per_sec(void);       /* voltas no último segundo */
uint32_t app_loops_ref(void);           /* referência de repouso (máximo) */
uint32_t app_cpu_load_permille(void);   /* carga em ‰ */

#endif /* APP_H */
