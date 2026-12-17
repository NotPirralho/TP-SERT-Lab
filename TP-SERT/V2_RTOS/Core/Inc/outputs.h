/* Acesso ao hardware: PWM do buzzer (PD13/TIM4_CH2) e LEDs 1, 2 e 3.
 *
 * Mutex mtx_out (com heranca de prioridade) protege o estado dos padroes e o hardware,
 * porque varias tarefas escrevem: Pattern (prio 5) e Control (prio 3).
 * Regras: chamar outputs_lock() antes de qualquer outputs_* ou de mexer no estado de
 * pattern.c; segurar o mutex o menos tempo possivel; nunca chamar filas ou log com ele. */
#ifndef OUTPUTS_H
#define OUTPUTS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
  LED_FORCE_OFF = 0,   /* comando LEDx OFF  */
  LED_FORCE_ON  = 1,   /* comando LEDx ON   */
  LED_AUTO      = 2    /* comando LEDx AUTO: segue o padrao automatico */
} led_mode_t;

/* Cria o mutex, poe o PWM em silencio e apaga os LEDs. Chamar antes de osKernelStart(). */
void outputs_init(void);

void outputs_lock(void);
void outputs_unlock(void);

/* As funcoes abaixo exigem o mutex tomado */

/* Batida do padrao: buzzer (tom em Hz) e LED 1 mudam juntos, na mesma funcao.
 * on = false silencia o buzzer e apaga o LED 1 (automatico). */
void outputs_beat(bool on, uint16_t tone_hz);

/* Nivel automatico do LED 2 (o comando LED2 ON/OFF pode sobrepor-se) */
void outputs_led2(bool on);
void outputs_led3(bool on);

/* Comandos USB: LED1/LED2 ON|OFF|AUTO (led = 1 ou 2) e BUZ OFF/ON */
void       outputs_set_led_mode(int led, led_mode_t mode);
led_mode_t outputs_get_led_mode(int led);
void       outputs_set_mute(bool muted);   /* mudo: os padroes continuam, sem som */
bool       outputs_is_muted(void);

/* Long press na emergencia: silencia so o buzzer (LEDs e padrao continuam) */
void       outputs_set_silenced(bool silenced);
bool       outputs_is_silenced(void);

#endif /* OUTPUTS_H */
