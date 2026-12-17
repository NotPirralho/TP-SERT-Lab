/**
 * @file    control.h
 * @brief   Arbitragem (secção 4): único módulo que decide o que o buzzer e os
 *          LEDs fazem, a partir das três fontes de controlo:
 *            1) emergência de CO2 (prioridade máxima)
 *            2) comandos USB
 *            3) botão
 *
 * Os outros módulos não mexem diretamente no buzzer: pedem ao control.
 */
#ifndef CONTROL_H
#define CONTROL_H

#include <stdint.h>
#include <stdbool.h>

void control_init(void);
void control_update(uint32_t now);   /* consome os eventos do botão */

/* Origem de um pedido (para o log da arbitragem) */
typedef enum { SRC_BUTTON = 0, SRC_USB } ctrl_src_t;

/* Pedidos de mudança de modo (botão ou USB). Devolvem false se foram
 * ignorados por causa da emergência (já registado no log). */
bool control_request_mode_a(ctrl_src_t src, uint32_t now);
bool control_request_mode_b(ctrl_src_t src, uint32_t now);
bool control_request_stop(ctrl_src_t src);

/* BUZ OFF / BUZ ON (USB). BUZ OFF é ignorado durante a emergência. */
bool control_request_buzzer_enable(bool enable);

/* Emergência de CO2 (chamado pelo módulo de CO2, passo 7) */
void control_set_emergency(bool on, uint32_t now);
bool control_in_emergency(void);

#endif /* CONTROL_H */
