/**
 * @file    leds.h
 * @brief   R3: LED1 (sincronizado com o buzzer), LED2 (rajadas 5 Hz),
 *          LED3 (emergência de CO2).
 *
 * LED1 e LED2 têm modo AUTO (comportamento do R3) ou forçado ON/OFF pelos
 * comandos USB, que prevalece até receber AUTO.
 */
#ifndef LEDS_H
#define LEDS_H

#include <stdint.h>
#include <stdbool.h>

typedef enum { LED_ID_1 = 0, LED_ID_2, LED_ID_COUNT } led_id_t;

typedef enum { LED_MODE_AUTO = 0, LED_MODE_ON, LED_MODE_OFF } led_mode_t;

void        leds_init(void);
void        leds_update(uint32_t now);   /* chamar logo após buzzer_update() */

void        leds_set_mode(led_id_t led, led_mode_t mode);
led_mode_t  leds_get_mode(led_id_t led);
const char *leds_mode_name(led_mode_t m);

void        leds_set_emergency(bool on); /* LED3 */

bool        leds_is_on(led_id_t led);    /* estado físico atual */
bool        leds_emergency_is_on(void);

#endif /* LEDS_H */
