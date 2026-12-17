#pragma once
#ifndef __ASSEMBLER__
#undef traceBLOCKING_ON_QUEUE_RECEIVE
#define traceBLOCKING_ON_QUEUE_RECEIVE(q) sv_sleep(pcTaskGetName(NULL)[0])
void ec_trace_poll(void);
void ec_mark(unsigned id,int on);
#endif
