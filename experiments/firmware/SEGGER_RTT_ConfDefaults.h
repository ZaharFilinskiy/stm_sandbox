#pragma once
#define SEGGER_RTT_MAX_NUM_UP_BUFFERS 2
#define SEGGER_SYSVIEW_RTT_CHANNEL 1
#define SEGGER_SYSVIEW_GET_TIMESTAMP() sv_clock()
unsigned sv_clock(void);
#define SEGGER_SYSVIEW_GET_INTERRUPT_ID() (*(volatile unsigned *)0xe000ed04 & 511u)
#define SEGGER_SYSVIEW_LOCK() {unsigned sv_key; __asm volatile("mrs %0, primask; cpsid i":"=r"(sv_key)::"memory")
#define SEGGER_SYSVIEW_UNLOCK() __asm volatile("msr primask, %0"::"r"(sv_key):"memory"); }
