/* RideCARE: botao azul (PA0). A ISR avisa a tarefa; a tarefa faz o debounce e
 * envia pela porta serie USB "P" (premido) ou "R" (largado).
 * O toque curto / longo e decidido no Qt. */
#include "button.h"

#include "main.h"
#include "FreeRTOS.h"
#include "task.h"
#include "usb_tx.h"

#define DEBOUNCE_MS 30

static TaskHandle_t s_task;

void button_isr(void)
{
  BaseType_t woken = pdFALSE;

  if (s_task != NULL)
  {
    vTaskNotifyGiveFromISR(s_task, &woken);
    portYIELD_FROM_ISR(woken);
  }
}

static void send(char c)
{
  uint8_t msg[2] = { (uint8_t)c, '\n' };
  usb_send(msg, 2);
}

static void button_task(void *arg)
{
  GPIO_PinState stable = GPIO_PIN_RESET;
  (void)arg;

  for (;;)
  {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);                 /* espera um flanco */
    while (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(DEBOUNCE_MS)) != 0) { }  /* estabilizar */

    GPIO_PinState level = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0);
    if (level != stable)
    {
      stable = level;
      HAL_GPIO_WritePin(GPIOD, GPIO_PIN_12, level);          /* LED verde: botao premido */
      send(level == GPIO_PIN_SET ? 'P' : 'R');
    }
  }
}

void button_init(void)
{
  usb_tx_init();
  BaseType_t ok = xTaskCreate(button_task, "Button", 256, NULL, 4, &s_task);
  configASSERT(ok == pdPASS);
  (void)ok;
}
