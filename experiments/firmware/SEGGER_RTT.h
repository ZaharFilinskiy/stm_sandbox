// Single-shot SWD capture. Store the original SystemView byte stream unchanged.
#pragma once
#define SEGGER_RTT_ConfigUpBuffer(...) ((void)0)
#define SEGGER_RTT_ConfigDownBuffer(...) ((void)0)
#define SEGGER_RTT_HASDATA(...) 0
#define SEGGER_RTT_ReadNoLock(...) 0
unsigned SEGGER_RTT_WriteSkipNoLock(unsigned channel, const void *data, unsigned len);
#define SEGGER_RTT_AllocUpBuffer(...) 1
