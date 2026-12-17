/* Acesso ao hardware: PWM do buzzer e LEDs (protegido por mutex) */
#include "outputs.h"

#include "main.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

extern TIM_HandleTypeDef htim4;       /* definido no main.c (TIM4, contador a 1 MHz) */

#define TIM4_COUNT_HZ   1000000u      /* 72 MHz / (prescaler 71 + 1) */
#define TONE_DEFAULT_HZ 2000u

#define LED1_PORT GPIOD
#define LED1_PIN  GPIO_PIN_12         /* verde    */
#define LED2_PORT GPIOD
#define LED2_PIN  GPIO_PIN_15         /* azul     */
#define LED3_PORT GPIOD
#define LED3_PIN  GPIO_PIN_14         /* vermelho: emergencia */

static SemaphoreHandle_t s_mtx;

/* Estado (so se mexe com o mutex tomado) */
static bool       s_beat_on;          /* o padrao automatico quer o buzzer ligado */
static uint16_t   s_tone = TONE_DEFAULT_HZ;
static bool       s_muted;            /* BUZ OFF */
static bool       s_silenced;         /* long press durante a emergencia */
static bool       s_led_auto[2];      /* nivel automatico do LED 1 e do LED 2 */
static led_mode_t s_led_mode[2] = { LED_AUTO, LED_AUTO };

static void apply_buzzer(void)
{
  if (s_beat_on && !s_muted && !s_silenced)
  {
    uint32_t arr = (TIM4_COUNT_HZ / s_tone) - 1u;

    __HAL_TIM_SET_AUTORELOAD(&htim4, arr);
    __HAL_TIM_SET_COUNTER(&htim4, 0);                                /* evita esperar uma volta inteira do contador */
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, (arr + 1u) / 2u);   /* 50 % de duty */
  }
  else
  {
    __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, 0);
  }
}

static bool led_level(int idx)
{
  switch (s_led_mode[idx])
  {
    case LED_FORCE_ON:  return true;
    case LED_FORCE_OFF: return false;
    default:            return s_led_auto[idx];
  }
}

static void apply_led(int idx)
{
  if (idx == 0)
  {
    HAL_GPIO_WritePin(LED1_PORT, LED1_PIN, led_level(0) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  }
  else
  {
    HAL_GPIO_WritePin(LED2_PORT, LED2_PIN, led_level(1) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  }
}

void outputs_init(void)
{
  s_mtx = xSemaphoreCreateMutex();    /* mutex do FreeRTOS: tem heranca de prioridade */
  configASSERT(s_mtx != NULL);

  __HAL_TIM_SET_COMPARE(&htim4, TIM_CHANNEL_2, 0);   /* silencio */
  HAL_TIM_PWM_Start(&htim4, TIM_CHANNEL_2);

  HAL_GPIO_WritePin(LED1_PORT, LED1_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED2_PORT, LED2_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LED3_PORT, LED3_PIN, GPIO_PIN_RESET);
}

void outputs_lock(void)
{
  (void)xSemaphoreTake(s_mtx, portMAX_DELAY);
}

void outputs_unlock(void)
{
  (void)xSemaphoreGive(s_mtx);
}

void outputs_beat(bool on, uint16_t tone_hz)
{
  s_beat_on = on;
  if (on)
  {
    s_tone = (tone_hz == 0u) ? TONE_DEFAULT_HZ : tone_hz;
  }
  s_led_auto[0] = on;

  apply_buzzer();      /* sem som se estiver mudo (BUZ OFF) */
  apply_led(0);        /* LED 1 na mesma funcao do buzzer: desfasamento de microssegundos (limite: 5 ms) */
}

void outputs_led2(bool on)
{
  s_led_auto[1] = on;
  apply_led(1);
}

void outputs_led3(bool on)
{
  HAL_GPIO_WritePin(LED3_PORT, LED3_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void outputs_set_led_mode(int led, led_mode_t mode)
{
  if ((led == 1) || (led == 2))
  {
    s_led_mode[led - 1] = mode;
    apply_led(led - 1);
  }
}

led_mode_t outputs_get_led_mode(int led)
{
  return ((led == 1) || (led == 2)) ? s_led_mode[led - 1] : LED_AUTO;
}

void outputs_set_mute(bool muted)
{
  s_muted = muted;
  apply_buzzer();      /* BUZ ON a meio de uma batida volta a soar de imediato */
}

bool outputs_is_muted(void)
{
  return s_muted;
}

void outputs_set_silenced(bool silenced)
{
  s_silenced = silenced;
  apply_buzzer();
}

bool outputs_is_silenced(void)
{
  return s_silenced;
}
