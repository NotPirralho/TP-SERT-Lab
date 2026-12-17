/**
 * @file    leds.c
 * @brief   R3: comportamento dos LEDs (ver leds.h).
 *
 * LED1 (AUTO): segue buzzer_phase_on(). leds_update() é chamado na mesma volta
 *   do super-loop, logo a seguir a buzzer_update(), por isso o desfasamento é
 *   de microssegundos (requisito: ≤ 5 ms). Com BUZ OFF continua a sincronizar.
 *
 * LED2 (AUTO): quando o buzzer arranca (Modo A, B ou emergência) guarda t0.
 *   Enquanto o buzzer estiver ativo, em cada janela de 3 s o primeiro segundo
 *   pisca a 5 Hz (100 ms ligado / 100 ms apagado):
 *       pos = (now − t0) mod 3000
 *       ligado ⇔ pos < 1000  e  (pos / 100) par
 *   Como deriva diretamente do tempo, não acumula erro. Uma mudança de modo
 *   (ex.: A → B) conta como nova ativação e reinicia t0.
 *
 * LED3: ligado fixo enquanto houver emergência de CO2.
 */
#include "leds.h"
#include "buzzer.h"
#include "log.h"
#include "main.h"
#include "meas.h"

#define LED2_BURST_MS     1000u
#define LED2_REPEAT_MS    3000u
#define LED2_HALF_PER_MS  100u

typedef struct
{
  GPIO_TypeDef *port;
  uint16_t      pin;
} led_hw_t;

static const led_hw_t hw[LED_ID_COUNT] =
{
  [LED_ID_1] = { LED1_GPIO_Port, LED1_Pin },
  [LED_ID_2] = { LED2_GPIO_Port, LED2_Pin },
};

static led_mode_t mode[LED_ID_COUNT];
static bool       state[LED_ID_COUNT];
static bool       emerg;

/* Jitter do Modo A: instante (DWT) da última subida do LED1 */
static uint32_t   led1_rise_cyc;
static uint32_t   led1_rise_sc;      /* buzzer_start_count() nessa subida */
static bool       led1_rise_valid;

static uint32_t   led2_t0;
static uint32_t   last_start_count;

static void write_led(led_id_t id, bool on)
{
  if (state[id] == on)
    return;                       /* só escreve no GPIO quando muda */
  state[id] = on;
  HAL_GPIO_WritePin(hw[id].port, hw[id].pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);

  meas_usb_led_written(id);           /* fecha a medição USB → LED, se armada */

  /* Período do LED1 no Modo A (entre subidas consecutivas do mesmo arranque) */
  if (id == LED_ID_1 && on)
  {
    uint32_t cyc = meas_cycles();
    uint32_t sc  = buzzer_start_count();
    bool same_run = led1_rise_valid && sc == led1_rise_sc &&
                    buzzer_mode() == BUZ_MODE_A && mode[LED_ID_1] == LED_MODE_AUTO;
    if (same_run)
      meas_add_since(MEAS_LED1_PER, led1_rise_cyc);
    led1_rise_cyc   = cyc;
    led1_rise_sc    = sc;
    led1_rise_valid = true;
  }
}

static bool led2_auto(uint32_t now)
{
  if (!buzzer_is_active())
    return false;

  /* Nova ativação do buzzer → recomeça o padrão */
  uint32_t sc = buzzer_start_count();
  if (sc != last_start_count)
  {
    last_start_count = sc;
    led2_t0 = now;
  }

  uint32_t pos = (now - led2_t0) % LED2_REPEAT_MS;
  return (pos < LED2_BURST_MS) && (((pos / LED2_HALF_PER_MS) & 1u) == 0u);
}

void leds_init(void)
{
  for (int i = 0; i < LED_ID_COUNT; i++)
  {
    mode[i]  = LED_MODE_AUTO;
    state[i] = true;              /* força a primeira escrita */
    write_led((led_id_t)i, false);
  }
  emerg = false;
  HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, GPIO_PIN_RESET);
  last_start_count = buzzer_start_count();
}

void leds_update(uint32_t now)
{
  bool auto_val[LED_ID_COUNT];
  auto_val[LED_ID_1] = buzzer_is_active() && buzzer_phase_on();
  auto_val[LED_ID_2] = led2_auto(now);

  for (int i = 0; i < LED_ID_COUNT; i++)
  {
    switch (mode[i])
    {
      case LED_MODE_ON:  write_led((led_id_t)i, true);        break;
      case LED_MODE_OFF: write_led((led_id_t)i, false);       break;
      default:           write_led((led_id_t)i, auto_val[i]); break;
    }
  }

  /* Um LEDx ON/OFF que não mudou o GPIO (já estava nesse nível) não conta */
  meas_usb_led_disarm_all();
}

void leds_set_mode(led_id_t led, led_mode_t m)
{
  if (led >= LED_ID_COUNT)
    return;
  mode[led] = m;
  if (led == LED_ID_1)
    led1_rise_valid = false;      /* o período seguinte não seria do Modo A puro */
  log_printf(LOG_LED, "LED%d %s", (int)led + 1, leds_mode_name(m));
}

led_mode_t leds_get_mode(led_id_t led) { return mode[led]; }

const char *leds_mode_name(led_mode_t m)
{
  switch (m)
  {
    case LED_MODE_ON:  return "ON";
    case LED_MODE_OFF: return "OFF";
    default:           return "AUTO";
  }
}

void leds_set_emergency(bool on)
{
  if (emerg == on)
    return;
  emerg = on;
  HAL_GPIO_WritePin(LED3_GPIO_Port, LED3_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
  log_printf(LOG_LED, "LED3 %s", on ? "ON" : "OFF");
}

bool leds_is_on(led_id_t led)    { return state[led]; }
bool leds_emergency_is_on(void)  { return emerg; }
