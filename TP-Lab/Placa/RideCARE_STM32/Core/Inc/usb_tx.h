#ifndef USB_TX_H
#define USB_TX_H
#include <stdint.h>

void usb_tx_init(void);                          /* cria o mutex (antes do kernel)  */
void usb_send(const uint8_t *dados, uint16_t n); /* envia por USB, seguro entre tarefas */

#endif
