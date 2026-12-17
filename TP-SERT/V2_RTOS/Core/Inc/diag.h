/* Diagnostico: folga das stacks (high water mark) e heap livre, para o comando STACK.
 * Cada modulo regista a sua tarefa logo depois de a criar. */
#ifndef DIAG_H
#define DIAG_H

#include "FreeRTOS.h"
#include "task.h"

/* Registar uma tarefa (chamar a seguir ao xTaskCreate, antes de osKernelStart()) */
void diag_register(const char *name, TaskHandle_t task);

/* Responde com a folga minima de cada stack (em palavras) e a heap livre */
void diag_report(void);

#endif /* DIAG_H */
