#include <string.h>
#include "SEGGER_SYSVIEW.h"
#include "SEGGER_RTT.h"
#include "hooks.h"
#define CNT (*(volatile unsigned *)0x40000c24)
static volatile int enabled;
static unsigned irq_depth;
struct {
    unsigned len, lost, origin;
    unsigned char buf[196608-12];
} sv_data;
unsigned sv_clock(void) {
    unsigned t = CNT;
    if (!sv_data.origin) sv_data.origin = t;
    return t;
}
unsigned SEGGER_RTT_WriteSkipNoLock(unsigned channel, const void *p, unsigned n) {
    (void)channel;
    if (n > sizeof sv_data.buf - sv_data.len) {
        sv_data.lost++;
        return 0;
    }
    memcpy(sv_data.buf + sv_data.len, p, n);
    sv_data.len += n;
    return n;
}
static int window(void) {
    if (!enabled) return 0;
    unsigned t = CNT;
    if (t > 2561000000u) enabled=0;
    // 24 ms centred on each of the 80 TIM5 deadlines.
    return t >= 32000000-768000 && t < 2560000000u+768000 &&
        (t+768000)%32000000 < 1536000;
}
void sv_in(unsigned id) {
    if (!window()) return;
    if (id=='r'||id=='l'||id=='c') SEGGER_SYSVIEW_OnTaskStartExec(id);
    else SEGGER_SYSVIEW_OnIdle();
}
void sv_out(void) {
    if (window()) SEGGER_SYSVIEW_OnTaskStopExec();
}
void sv_enter(void) {
    if (irq_depth || window()) {
        ++irq_depth;
        SEGGER_SYSVIEW_RecordEnterISR();
    }
}
void sv_exit(void) {
    if (irq_depth) {
        SEGGER_SYSVIEW_RecordExitISR();
        --irq_depth;
    }
}
#ifdef __ZEPHYR__
#define OS "Zephyr"
void sys_trace_isr_enter_user(void) {sv_enter();}
void sys_trace_isr_exit_user(void) {sv_exit();}
void sys_trace_thread_switched_out_user(void) {sv_out();}
#else
#define OS "FreeRTOS"
#endif
static void describe(void) {
    SEGGER_SYSVIEW_SendSysDesc("N=Radio,D=STM32H755,O=" OS);
    SEGGER_SYSVIEW_SendSysDesc("I#15=SysTick,I#44=TIM2,I#55=USART3");
}
void __real_latency_start(void);
void __wrap_latency_start(void) {
    __real_latency_start();
    SEGGER_SYSVIEW_Init(64000000,64000000,0,describe);
    SEGGER_SYSVIEW_Start();
    SEGGER_SYSVIEW_TASKINFO tasks[]={{'r',"radio",1,0,0,0},{'l',"lwip",1,0,0,0},{'c',"cli",1,0,0,0}};
    for (int i=0;i<3;i++) SEGGER_SYSVIEW_SendTaskInfo(tasks+i);
    enabled=1;
}

void sv_ready(unsigned id) {
    if (window() && id!='i') SEGGER_SYSVIEW_OnTaskStartReady(id);
}
void sv_sleep(unsigned id) {
    if (window() && id!='i') SEGGER_SYSVIEW_OnTaskStopReady(id, 1);
}
void __real_latency_load(void);
void __wrap_latency_load(void) {
    int active = window();
    if (active) SEGGER_SYSVIEW_MarkStart(1);
    __real_latency_load();
    if (active) SEGGER_SYSVIEW_MarkStop(1);
}
