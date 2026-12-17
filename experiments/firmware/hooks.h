#pragma once
#ifndef __ASSEMBLER__
void sv_ready(unsigned id);
void sv_sleep(unsigned id);
void sv_in(unsigned id);
void sv_out(void);
void sv_enter(void);
void sv_exit(void);
#ifndef __ZEPHYR__
#define traceMOVED_TASK_TO_READY_STATE(t) sv_ready((t)->pcTaskName[0])
#define traceTASK_DELAY() sv_sleep(pxCurrentTCB->pcTaskName[0])
#define traceBLOCKING_ON_QUEUE_RECEIVE(q) sv_sleep('c')
#define traceTASK_SWITCHED_IN() sv_in(pxCurrentTCB->pcTaskName[0])
#define traceTASK_SWITCHED_OUT() sv_out()
#endif
#endif
