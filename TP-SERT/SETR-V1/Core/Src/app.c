/**
 * @file    app.c
 * @brief   V1 Bare Metal: super-loop.
 *
 * Arquitetura "time-driven" / síncrona: o while(1) chama, em cada volta, a
 * função update() de cada módulo. Nenhuma função espera: cada uma verifica se
 * já chegou o seu prazo (time_reached) ou se há uma flag de uma ISR, faz o que
 * tem a fazer e devolve logo o controlo.
 *
 * As ISR são curtas: só registam o instante e ativam uma flag volatile
 * (botão: button.c; USB RX: usb_comm.c).
 *
 * Ordem dentro de cada volta:
 *   entradas (botão, USB, CO2) → decisão (control) → saídas (buzzer, LEDs) → envio USB
 * O LED1 é atualizado logo a seguir ao buzzer, na mesma volta, para ficar
 * sincronizado (≤ 5 ms).
 */
#include "app.h"
#include "main.h"
#include "usb_comm.h"
#include "log.h"
#include "cmd.h"
#include "button.h"
#include "buzzer.h"
#include "leds.h"
#include "control.h"
#include "co2.h"
#include "meas.h"

/* ---------- Medição de carga de CPU (contador no super-loop) ---------- */
static uint32_t loop_count;
static uint32_t loops_last_sec;
static uint32_t loops_ref;        /* máximo observado ≈ sistema em repouso */
static uint32_t next_sec;

static void dwt_init(void)
{
  /* Contador de ciclos (DWT->CYCCNT, 168 MHz) para medir latências. */
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;
}

void app_init(void)
{
  dwt_init();
  meas_init();
  usb_comm_init();

  HAL_GPIO_WritePin(TP1_GPIO_Port, TP1_Pin, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(TP2_GPIO_Port, TP2_Pin, GPIO_PIN_RESET);

  button_init();
  buzzer_init();
  leds_init();
  control_init();
  co2_init();

  next_sec = HAL_GetTick() + 1000;
  log_printf(LOG_SYS, "BOOT V1 bare-metal");
}

void app_step(void)
{
  uint32_t now = HAL_GetTick();

  /* Entradas */
  button_update(now);
  cmd_update(now);
  co2_update(now);

  /* Decisão */
  control_update(now);

  /* Saídas */
  buzzer_update(now);
  leds_update(now);

  /* Estatística de 1 s (carga de CPU) */
  if (time_reached(now, next_sec))
  {
    next_sec += 1000;
    loops_last_sec = loop_count;
    if (loop_count > loops_ref)
      loops_ref = loop_count;
    loop_count = 0;
  }

  /* Envio do que estiver em fila para o USB */
  usb_comm_poll();

  loop_count++;
}

uint32_t app_loops_per_sec(void)
{
  return loops_last_sec;
}

uint32_t app_loops_ref(void)
{
  return loops_ref;
}

/* Carga de CPU = 1 − voltas/s ÷ voltas/s em repouso.
 * Cada volta "vazia" (nada a fazer) custa sempre o mesmo, por isso quanto
 * mais tempo os módulos gastam a trabalhar, menos voltas cabem num segundo.
 * A referência é o máximo de voltas/s já observado (repouso, sem buzzer nem
 * tráfego USB); deixar o sistema uns segundos em repouso após o arranque. */
uint32_t app_cpu_load_permille(void)
{
  if (loops_ref == 0 || loops_last_sec >= loops_ref)
    return 0;
  return (uint32_t)(1000ull - (1000ull * loops_last_sec) / loops_ref);
}
