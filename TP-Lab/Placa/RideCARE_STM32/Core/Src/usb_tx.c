/* Envio USB partilhado: o botao e o acelerometro enviam sem se atropelarem. */
#include "usb_tx.h"

#include <string.h>
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include "usb_device.h"
#include "usbd_cdc_if.h"

extern USBD_HandleTypeDef hUsbDeviceFS;

static SemaphoreHandle_t s_mutex;
static uint8_t s_buf[64];

void usb_tx_init(void)
{
  if (s_mutex == NULL) s_mutex = xSemaphoreCreateMutex();
}

void usb_send(const uint8_t *dados, uint16_t n)
{
  if (s_mutex == NULL || n > sizeof(s_buf)) return;
  if (hUsbDeviceFS.dev_state != USBD_STATE_CONFIGURED) return;   /* sem PC ligado */

  xSemaphoreTake(s_mutex, portMAX_DELAY);
  memcpy(s_buf, dados, n);                       /* o USB continua a ler depois de sair */
  for (int i = 0; i < 20; i++)                   /* tenta ate 20 ms se estiver ocupado */
  {
    if (CDC_Transmit_FS(s_buf, n) != USBD_BUSY) break;
    vTaskDelay(pdMS_TO_TICKS(1));
  }
  xSemaphoreGive(s_mutex);
}
