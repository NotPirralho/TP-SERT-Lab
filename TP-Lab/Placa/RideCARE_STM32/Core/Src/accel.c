/* Acelerometro da STM32F407 Discovery (SPI1, CS = PE3).
 * Funciona com os dois chips que existem nesta placa:
 *   LIS302DL (WHO_AM_I = 0x3B)  e  LIS3DSH (WHO_AM_I = 0x3F).
 * Envia pela porta serie USB, 10 vezes por segundo:  A,x,y,z\n   (em mg)  */
#include "accel.h"

#include <stdio.h>
#include "main.h"
#include "FreeRTOS.h"
#include "task.h"
#include "usb_tx.h"

extern SPI_HandleTypeDef hspi1;        /* criado pelo CubeMX */

#define CS_LOW()   HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_RESET)
#define CS_HIGH()  HAL_GPIO_WritePin(GPIOE, GPIO_PIN_3, GPIO_PIN_SET)

static uint8_t s_chip;                 /* valor de WHO_AM_I */

static void escrever(uint8_t reg, uint8_t valor)
{
  uint8_t tx[2] = { reg, valor };
  uint8_t rx[2];
  CS_LOW();
  HAL_SPI_TransmitReceive(&hspi1, tx, rx, 2, 10);
  CS_HIGH();
}

static void ler(uint8_t reg, uint8_t *dst, uint16_t n)
{
  uint8_t cmd = 0x80 | reg;            /* bit 7 = leitura */
  uint8_t tx[8] = { 0 };
  uint8_t rx[8] = { 0 };
  if (s_chip == 0x3B && n > 1) cmd |= 0x40;   /* LIS302DL: auto-incremento */
  tx[0] = cmd;
  CS_LOW();
  HAL_SPI_TransmitReceive(&hspi1, tx, rx, n + 1, 10);   /* 1.o byte recebido = lixo */
  CS_HIGH();
  for (uint16_t i = 0; i < n; i++) dst[i] = rx[i + 1];
}

static int ler_mg(int *x, int *y, int *z)
{
  uint8_t b[6];
  if (s_chip == 0x3B)                  /* LIS302DL: int8, 18 mg por unidade */
  {
    ler(0x29, b, 6);
    *x = (int8_t)b[0] * 18;
    *y = (int8_t)b[2] * 18;
    *z = (int8_t)b[4] * 18;
    return 1;
  }
  if (s_chip == 0x3F)                  /* LIS3DSH: int16, 0,06 mg por unidade */
  {
    ler(0x28, b, 6);
    *x = (int16_t)(b[0] | (b[1] << 8)) * 60 / 1000;
    *y = (int16_t)(b[2] | (b[3] << 8)) * 60 / 1000;
    *z = (int16_t)(b[4] | (b[5] << 8)) * 60 / 1000;
    return 1;
  }
  return 0;
}

/* Le o WHO_AM_I e configura o chip. Devolve 1 se reconheceu. */
static int detetar_chip(void)
{
  uint8_t id = 0;
  s_chip = 0;
  ler(0x0F, &id, 1);
  if (id == 0x3B) { s_chip = id; escrever(0x20, 0x47); return 1; }              /* LIS302DL */
  if (id == 0x3F) { s_chip = id; escrever(0x20, 0x67); escrever(0x24, 0x00); return 1; } /* LIS3DSH */

  char linha[16];                       /* diagnostico: mostra o que leu */
  int n = snprintf(linha, sizeof(linha), "C,%02X\n", id);
  usb_send((uint8_t *)linha, (uint16_t)n);
  return 0;
}

static void accel_task(void *arg)
{
  (void)arg;
  CS_HIGH();
  vTaskDelay(pdMS_TO_TICKS(2000));      /* espera o PC abrir a porta */

  for (;;)
  {
    if (s_chip == 0)
    {
      if (!detetar_chip()) { vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
    }

    int x, y, z;
    if (ler_mg(&x, &y, &z))
    {
      char linha[40];
      int n = snprintf(linha, sizeof(linha), "A,%d,%d,%d\n", x, y, z);
      usb_send((uint8_t *)linha, (uint16_t)n);
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void accel_init(void)
{
  usb_tx_init();
  xTaskCreate(accel_task, "Accel", 512, NULL, 3, NULL);
}
