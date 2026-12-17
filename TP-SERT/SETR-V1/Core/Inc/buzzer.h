/**
 * @file    buzzer.h
 * @brief   R2: buzzer passivo por PWM (TIM3_CH1, PA6) e padrões liga/desliga.
 *
 * TIM3: TIM3CLK = 84 MHz, prescaler 83 → contador a 1 MHz.
 *       Tom de f Hz: ARR = 1e6/f − 1, CCR = (ARR+1)/2 (duty 50 %).
 *       Fase "desligada": CCR = 0 (saída a 0, o timer continua a contar).
 *
 * Cadência liga/desliga gerada no super-loop com prazos absolutos
 * (next += meio_período), por isso não acumula deriva.
 */
#ifndef BUZZER_H
#define BUZZER_H

#include <stdint.h>
#include <stdbool.h>

#define BUZ_FREQ_A_DEFAULT  2000u
#define BUZ_FREQ_A_MIN      500u
#define BUZ_FREQ_A_MAX      4000u
#define BUZ_FREQ_A_STEP     250u
#define BUZ_FREQ_B          2500u   /* não especificado no enunciado: escolha do grupo */
#define BUZ_FREQ_EMERG      3000u

typedef enum
{
  BUZ_MODE_OFF = 0,
  BUZ_MODE_A,        /* 500/500 ms, contínuo */
  BUZ_MODE_B,        /* 150/150 ms, 10 ciclos e termina sozinho */
  BUZ_MODE_EMERG     /* 100/100 ms, 3000 Hz, até acabar a emergência */
} buz_mode_t;

void        buzzer_init(void);
void        buzzer_update(uint32_t now);

void        buzzer_start(buz_mode_t mode, uint32_t now);  /* (re)inicia o padrão */
void        buzzer_stop(void);

/* Mudo: o padrão continua a evoluir (e o LED1 a sincronizar), mas sem som.
 * Há duas causas independentes:
 *   - nos modos A/B só conta BUZ_MUTE_USB;
 *   - na emergência só conta BUZ_MUTE_EMERG_ACK (BUZ OFF não a silencia). */
#define BUZ_MUTE_USB        0x01u  /* comando BUZ OFF (até BUZ ON) */
#define BUZ_MUTE_EMERG_ACK  0x02u  /* long press durante a emergência */

void        buzzer_set_mute(uint8_t reason, bool on);
bool        buzzer_is_muted(void);             /* mudo efetivo no modo atual */
bool        buzzer_mute_reason(uint8_t reason);

/* Frequência do Modo A: aplicada no início da fase ligada seguinte */
bool        buzzer_freq_a_step(int dir);   /* +1 / −1; false se fora do intervalo */
uint32_t    buzzer_freq_a(void);

buz_mode_t  buzzer_mode(void);
const char *buzzer_mode_name(buz_mode_t m);
bool        buzzer_is_active(void);        /* há um padrão a correr */
bool        buzzer_phase_on(void);         /* fase "ligada" do padrão (p/ LED1) */
uint32_t    buzzer_start_count(void);      /* incrementa a cada buzzer_start() */

#endif /* BUZZER_H */
