/**
 * @file    ringbuf.c
 * @brief   Buffer circular SPSC (ver ringbuf.h).
 */
#include "ringbuf.h"
#include "main.h"   /* __DMB() (CMSIS) */

void rb_init(ringbuf_t *rb, uint8_t *mem, uint32_t size)
{
  rb->buf  = mem;
  rb->size = size;
  rb->head = 0;
  rb->tail = 0;
}

uint32_t rb_used(const ringbuf_t *rb)
{
  return rb->head - rb->tail;
}

uint32_t rb_free(const ringbuf_t *rb)
{
  return rb->size - (rb->head - rb->tail);
}

bool rb_write(ringbuf_t *rb, const uint8_t *data, uint32_t len)
{
  if (len > rb_free(rb))
    return false;

  uint32_t h = rb->head;
  for (uint32_t i = 0; i < len; i++)
    rb->buf[(h + i) & (rb->size - 1)] = data[i];

  /* Garante que os dados ficam escritos ANTES de publicar o novo head
   * (o consumidor pode estar numa ISR / ler a qualquer momento). */
  __DMB();
  rb->head = h + len;
  return true;
}

int rb_getc(ringbuf_t *rb)
{
  uint32_t t = rb->tail;
  if (rb->head == t)
    return -1;

  uint8_t c = rb->buf[t & (rb->size - 1)];
  __DMB();
  rb->tail = t + 1;
  return c;
}

uint32_t rb_peek_contig(const ringbuf_t *rb, const uint8_t **p)
{
  uint32_t used = rb->head - rb->tail;
  uint32_t idx  = rb->tail & (rb->size - 1);
  uint32_t until_end = rb->size - idx;

  *p = &rb->buf[idx];
  return (used < until_end) ? used : until_end;
}

void rb_consume(ringbuf_t *rb, uint32_t n)
{
  __DMB();
  rb->tail += n;
}
