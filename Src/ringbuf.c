#include"ringbuf.h"

static uint8_t s_buf[RB_SIZE];
static volatile uint16_t s_head;
static volatile uint16_t s_tail;

void rb_init(void)
{
	s_head=0;
	s_tail=0;
}

int rb_put(uint8_t b)
{
	uint16_t next=(uint16_t)((s_head+1)&(RB_SIZE-1));
	if(next==s_tail)
	{
		return -1;
	}
	s_buf[s_head]=b;
	s_head=next;
	return 0;
}

int rb_get(uint8_t *b)
{
	if(s_head==s_tail)
	{
		return -1;
	}
	*b=s_buf[s_tail];
	s_tail=(uint16_t)((s_tail+1)&(RB_SIZE-1));
	return 0;
}

int rb_count(void)
{
	return (int)((s_head-s_tail+RB_SIZE)&(RB_SIZE-1));
}
