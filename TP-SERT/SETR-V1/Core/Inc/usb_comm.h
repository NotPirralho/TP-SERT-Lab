/**
 * @file    usb_comm.h
 * @brief   Transporte USB CDC (porta série virtual) não bloqueante.
 *
 * TX: quem escreve (log, respostas) coloca bytes num buffer circular com
 *     usb_comm_write(), que NUNCA espera. O super-loop chama usb_comm_poll()
 *     que, quando o USB está livre, envia o próximo bloco.
 * RX: a ISR do USB (CDC_Receive_FS) chama usb_comm_rx_isr(), que só copia os
 *     bytes para outro buffer circular. O super-loop junta-os em linhas com
 *     usb_comm_readline().
 */
#ifndef USB_COMM_H
#define USB_COMM_H

#include <stdint.h>
#include <stdbool.h>

#define USB_LINE_MAX  64   /* tamanho máximo de um comando (sem '\n') */

typedef enum
{
  USB_LINE_NONE = 0,   /* ainda não há linha completa */
  USB_LINE_OK,         /* linha completa copiada para o buffer */
  USB_LINE_TOO_LONG    /* linha excedeu USB_LINE_MAX e foi descartada */
} usb_line_t;

void       usb_comm_init(void);
bool       usb_comm_is_connected(void);

/* TX (chamar só do super-loop). Tudo ou nada: false se não couber. */
bool       usb_comm_write(const char *data, uint32_t len);
void       usb_comm_poll(void);

/* RX */
void       usb_comm_rx_isr(const uint8_t *data, uint32_t len);   /* só na ISR */
usb_line_t usb_comm_readline(char *out, uint32_t out_size);      /* super-loop */

/* Instante (ciclos DWT) em que a ISR recebeu o '\n' da última linha lida
 * com usb_comm_readline(); 0 se não houver registo. */
uint32_t   usb_comm_line_rx_cycles(void);

/* Estatísticas */
uint32_t   usb_comm_rx_overflows(void);
uint32_t   usb_comm_tx_used(void);

#endif /* USB_COMM_H */
