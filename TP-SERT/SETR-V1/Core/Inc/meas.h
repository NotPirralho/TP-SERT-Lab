/**
 * @file    meas.h
 * @brief   Medições da secção 6 com o contador de ciclos DWT (168 MHz).
 *
 * Complementa o analisador lógico (TP1 = flancos do botão na ISR,
 * TP2 = arranque do PWM). Todas as amostras são guardadas em µs como
 * estatística (n, mín, média, máx, desvio-padrão), lida com o comando MEAS.
 *
 *  BTN_BUZ  : ISR do último flanco do botão → arranque do PWM.
 *             Inclui, por definição do R1, o debounce (30 ms) e a janela de
 *             classificação (400 ms); o atraso próprio do sistema é
 *             o valor − 430 ms.
 *  USB_LED  : ISR USB que recebeu o '\n' do comando LEDx ON/OFF → escrita
 *             no GPIO do LED.
 *  LED1_PER : período do LED1 no Modo A (nominal 1 000 000 µs) → jitter.
 *
 * DWT->CYCCNT dá a volta a cada ~25,6 s; como só se medem intervalos
 * < 25 s, a subtração sem sinal continua correta.
 */
#ifndef MEAS_H
#define MEAS_H

#include <stdint.h>
#include <stdbool.h>
#include "main.h"   /* DWT */
#include "leds.h"

typedef enum
{
  MEAS_BTN_BUZ = 0,
  MEAS_USB_LED,
  MEAS_LED1_PER,
  MEAS_COUNT
} meas_id_t;

static inline uint32_t meas_cycles(void)
{
  return DWT->CYCCNT;
}

void meas_init(void);
void meas_reset(void);

/* Junta uma amostra: intervalo entre start_cyc e o instante atual */
void meas_add_since(meas_id_t id, uint32_t start_cyc);
/* Junta uma amostra já em µs */
void meas_add_us(meas_id_t id, uint32_t us);

/* USB → LED: o cmd "arma" a medição com o instante de receção; o leds.c
 * fecha-a quando escreve no GPIO. Se o LED não mudar, a medição é anulada. */
void meas_usb_led_arm(led_id_t led, uint32_t rx_cyc);
void meas_usb_led_written(led_id_t led);
void meas_usb_led_disarm_all(void);

/* Envia as estatísticas como linhas "MEAS ..." (resposta ao comando MEAS) */
void meas_report(void);

#endif /* MEAS_H */
