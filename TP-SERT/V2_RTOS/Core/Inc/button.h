/* Botao (PA0): debounce e deteccao de padroes (R1).
 * A ISR so avisa a tarefa Button; a tarefa trata do debounce e classifica:
 *   clique simples, duplo, triplo (4 ou mais cliques contam como triplo) e long press. */
#ifndef BUTTON_H
#define BUTTON_H

/* Cria a tarefa Button. Chamar antes de osKernelStart(), depois de control_init(). */
void button_init(void);

/* Chamar de HAL_GPIO_EXTI_Callback() quando GPIO_Pin == GPIO_PIN_0 */
void button_isr(void);

#endif /* BUTTON_H */
