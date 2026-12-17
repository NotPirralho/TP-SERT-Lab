/**
 * @file    usb_comm.c
 * @brief   Transporte USB CDC não bloqueante (ver usb_comm.h).
 */
#include "usb_comm.h"
#include "ringbuf.h"
#include "usbd_cdc_if.h"
#include "meas.h"
#include <string.h>

extern USBD_HandleTypeDef hUsbDeviceFS;

#define TX_RB_SIZE   2048u   /* potência de 2 */
#define RX_RB_SIZE   512u    /* potência de 2 */
#define TX_CHUNK_MAX 256u    /* bytes enviados por transferência USB */

static uint8_t   tx_mem[TX_RB_SIZE];
static uint8_t   rx_mem[RX_RB_SIZE];
static ringbuf_t tx_rb;
static ringbuf_t rx_rb;

/* O CDC_Transmit_FS não copia os dados: guarda o ponteiro e envia mais tarde
 * por interrupção. Por isso o bloco em envio tem de estar num buffer
 * ESTÁTICO, que só é reutilizado quando TxState volta a 0. */
static uint8_t tx_chunk[TX_CHUNK_MAX];

static volatile uint32_t rx_overflows;

/* Instante de receção de cada '\n' (para a latência USB → LED).
 * Fila SPSC (produtor: ISR; consumidor: super-loop). Cada entrada guarda a
 * posição do '\n' no buffer de RX, para emparelhar sempre com a linha certa
 * mesmo que alguma entrada se perca. */
#define NL_TS_Q 16u
typedef struct { uint32_t pos; uint32_t cyc; } nl_ts_t;
static nl_ts_t           nl_ts[NL_TS_Q];
static volatile uint32_t nl_head, nl_tail;
static uint32_t          line_rx_cyc;      /* instante da última linha lida */

/* Montagem da linha recebida */
static char     line_buf[USB_LINE_MAX + 1];
static uint32_t line_len;
static bool     line_discard;

void usb_comm_init(void)
{
  rb_init(&tx_rb, tx_mem, TX_RB_SIZE);
  rb_init(&rx_rb, rx_mem, RX_RB_SIZE);
  rx_overflows = 0;
  line_len     = 0;
  line_discard = false;
}

bool usb_comm_is_connected(void)
{
  return (hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED) &&
         (hUsbDeviceFS.pClassData != NULL);
}

bool usb_comm_write(const char *data, uint32_t len)
{
  return rb_write(&tx_rb, (const uint8_t *)data, len);
}

void usb_comm_poll(void)
{
  /* Antes da enumeração pClassData é NULL e o CDC_Transmit_FS faria
   * HardFault, por isso verifica-se sempre a ligação primeiro. */
  if (!usb_comm_is_connected())
    return;

  USBD_CDC_HandleTypeDef *hcdc = (USBD_CDC_HandleTypeDef *)hUsbDeviceFS.pClassData;
  if (hcdc->TxState != 0)
    return;                       /* transferência anterior ainda a decorrer */

  const uint8_t *p;
  uint32_t n = rb_peek_contig(&tx_rb, &p);
  if (n == 0)
    return;
  if (n > TX_CHUNK_MAX)
    n = TX_CHUNK_MAX;

  memcpy(tx_chunk, p, n);
  if (CDC_Transmit_FS(tx_chunk, (uint16_t)n) == USBD_OK)
    rb_consume(&tx_rb, n);        /* só retira do buffer se o envio arrancou */
}

void usb_comm_rx_isr(const uint8_t *data, uint32_t len)
{
  /* Curto: só copia. Se não couber, descarta o pacote e conta. */
  uint32_t cyc  = meas_cycles();
  uint32_t base = rx_rb.head;               /* posição do 1.º byte deste pacote */
  if (!rb_write(&rx_rb, data, len))
  {
    rx_overflows++;
    return;
  }

  for (uint32_t i = 0; i < len; i++)
  {
    if (data[i] == '\n' && (nl_head - nl_tail) < NL_TS_Q)
    {
      nl_ts[nl_head % NL_TS_Q].pos = base + i;
      nl_ts[nl_head % NL_TS_Q].cyc = cyc;
      __DMB();
      nl_head++;
    }
  }
}

/* Procura o instante de receção do '\n' que está na posição pos. */
static uint32_t take_nl_timestamp(uint32_t pos)
{
  while (nl_tail != nl_head)
  {
    nl_ts_t e = nl_ts[nl_tail % NL_TS_Q];
    if ((int32_t)(e.pos - pos) > 0)
      return 0;                             /* ainda não chegou a este: sem registo */
    nl_tail++;
    if (e.pos == pos)
      return e.cyc;
  }
  return 0;
}

usb_line_t usb_comm_readline(char *out, uint32_t out_size)
{
  int c;
  while ((c = rb_getc(&rx_rb)) >= 0)
  {
    if (c == '\r')
      continue;                   /* aceita "\r\n" e "\n" */

    if (c == '\n')
    {
      line_rx_cyc = take_nl_timestamp(rx_rb.tail - 1u);
      if (line_discard)
      {
        line_discard = false;
        line_len = 0;
        return USB_LINE_TOO_LONG;
      }
      if (line_len == 0)
        continue;                 /* ignora linhas vazias */

      line_buf[line_len] = '\0';
      uint32_t n = (line_len < out_size - 1) ? line_len : out_size - 1;
      memcpy(out, line_buf, n);
      out[n] = '\0';
      line_len = 0;
      return USB_LINE_OK;         /* uma linha de cada vez por volta do loop */
    }

    if (line_discard)
      continue;
    if (line_len < USB_LINE_MAX)
      line_buf[line_len++] = (char)c;
    else
      line_discard = true;        /* demasiado longa: descarta até ao '\n' */
  }
  return USB_LINE_NONE;
}

uint32_t usb_comm_line_rx_cycles(void)
{
  return line_rx_cyc;
}

uint32_t usb_comm_rx_overflows(void)
{
  return rx_overflows;
}

uint32_t usb_comm_tx_used(void)
{
  return rb_used(&tx_rb);
}
