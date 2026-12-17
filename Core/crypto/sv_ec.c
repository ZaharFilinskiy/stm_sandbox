#include <string.h>
#include "SEGGER_SYSVIEW.h"
#include "SEGGER_RTT.h"
#include "hooks.h"
#define CNT (*(volatile unsigned *)0x40000c24)
static volatile int enabled;
static unsigned irq_depth;
#define CAP 131072u
volatile unsigned sv_request;
struct {
    volatile unsigned len;
    unsigned origin;
    unsigned char buf[CAP];
} sv_data;
unsigned sv_clock(void) {return CNT;}
unsigned SEGGER_RTT_WriteSkipNoLock(unsigned channel,const void *p,unsigned n) {
    (void)channel;
    unsigned pos=sv_data.len&(CAP-1), first=n<CAP-pos?n:CAP-pos;
    memcpy(sv_data.buf+pos,p,first);
    if(n>first) memcpy(sv_data.buf,(const unsigned char *)p+first,n-first);
    __asm volatile("dmb" ::: "memory");
    sv_data.len+=n;
    return n;
}
static int window(void) {return enabled;}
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
void ec_trace_poll(void) {
    if (!sv_request) return;
    unsigned key;
    __asm volatile("mrs %0, primask; cpsid i":"=r"(key)::"memory");
    if (sv_request==1 && !enabled) {
        sv_data.len=0;
        sv_data.origin=CNT;
        SEGGER_SYSVIEW_Init(64000000,64000000,0,describe);
        SEGGER_SYSVIEW_Start();
        SEGGER_SYSVIEW_TASKINFO tasks[]={{'r',"Radio + AEAD",1,0,0,0},{'l',"Ethernet + Modbus",1,0,0,0},{'c',"UART CLI",1,0,0,0}};
        for (int i=0;i<3;i++) SEGGER_SYSVIEW_SendTaskInfo(tasks+i);
        SEGGER_SYSVIEW_NameMarker(1,"Selected RX");
        SEGGER_SYSVIEW_NameMarker(2,"AEAD");
        SEGGER_SYSVIEW_NameMarker(3,"RF fragment");
        enabled=1;
        sv_in('l');
    } else if (enabled && sv_request==2) {
        sv_out();
        enabled=0;
        SEGGER_SYSVIEW_Stop();
    }
    sv_request=0;
    __asm volatile("msr primask, %0"::"r"(key):"memory");
}
void ec_mark(unsigned id,int on) {
    if (!enabled) return;
    if(on) SEGGER_SYSVIEW_MarkStart(id);
    else SEGGER_SYSVIEW_MarkStop(id);
}
void sv_ready(unsigned id) {
    if (window() && id!='i') SEGGER_SYSVIEW_OnTaskStartReady(id);
}
void sv_sleep(unsigned id) {
    if (window() && id!='i') SEGGER_SYSVIEW_OnTaskStopReady(id, 1);
}
