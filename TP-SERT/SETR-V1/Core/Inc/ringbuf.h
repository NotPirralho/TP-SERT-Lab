/**
 * @file    ringbuf.h
 * @brief   Buffer circular de bytes, 1 produtor / 1 consumidor (SPSC).
 *
 * Seguro sem secções críticas desde que exista UM só produtor (só escreve
 * em head) e UM só consumidor (só escreve em tail). Pode ser usado entre uma
 * ISR e o super-loop (ex.: receção USB).
 *
 * head e tail são contadores livres (nunca se fazem "wrap" manualmente):
 * ocupação = head - tail, e o índice real é contador & (size - 1).
 * Por isso o tamanho TEM de ser potência de 2.
 */
#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdint.h>
#include <stdbool.h>

typedef struct
{
  uint8_t          *buf;
  uint32_t          size;   /* potência de 2 */
  volatile uint32_t head;   /* escrito só pelo produtor */
  volatile uint32_t tail;   /* escrito só pelo consumidor */
} ringbuf_t;

void     rb_init(ringbuf_t *rb, uint8_t *mem, uint32_t size);
uint32_t rb_used(const ringbuf_t *rb);
uint32_t rb_free(const ringbuf_t *rb);

/* Produtor: escreve tudo ou nada. Devolve false se não couber. */
bool     rb_write(ringbuf_t *rb, const uint8_t *data, uint32_t len);

/* Consumidor: lê um byte. Devolve -1 se vazio. */
int      rb_getc(ringbuf_t *rb);

/* Consumidor: devolve ponteiro e tamanho do maior bloco contíguo disponível
 * (sem o retirar). Depois de usado, chamar rb_consume(). */
uint32_t rb_peek_contig(const ringbuf_t *rb, const uint8_t **p);
void     rb_consume(ringbuf_t *rb, uint32_t n);

#endif /* RINGBUF_H */
