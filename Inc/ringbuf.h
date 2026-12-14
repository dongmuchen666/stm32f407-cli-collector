#ifndef __RINGBUF_H
#define __RINGBUF_H

#include <stdint.h>

#define RB_SIZE 256

void rb_init(void);
int  rb_put(uint8_t b);
int  rb_get(uint8_t *b);
int  rb_count(void);

#endif
