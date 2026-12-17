#ifndef SV_TRACE
#define ec_mark(id,on) ((void)0)
#endif
#include "bridge.h"
#include "protocol.h"
#include "nrf_radio.h"
#include "stm32h7xx_hal.h"
#ifndef EC_LOOP
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#endif
#include "lwip/netif.h"
#include <string.h>

enum { DEPTH=8, HISTORY=256 };
struct sample {
    uint32_t id,tid,len,rx,queued,start,end,spi,tx,sent,result;
};
struct slot {
    struct sample s;
    uint8_t frame[FRAME_MAX];
};
static struct slot pool[DEPTH];
#ifdef EC_LOOP
// One producer (network), one consumer. Keep the slot until TX completes.
// Monotone uint32 counters wrap safely since DEPTH divides 2^32.
static volatile uint32_t published, released;
#ifdef EC_ZEPHYR
extern void ec_notify(void);
#endif
#ifdef SV_TRACE
extern void ec_mark(unsigned,int);
#endif
#else
static QueueHandle_t available,work;
#endif
static uint8_t msg[MSG_MAX], key[16];
static uint32_t sequence;
static struct sample *first_spi;
volatile struct counts ec_stats;
volatile struct sample ec_log[HISTORY];
// SWD writes a fresh random key then commits. BSS is cleared at every boot.
// Once armed, no further key is accepted until reset.
volatile struct { uint8_t bytes[16]; uint32_t commit; } ec_key;
#ifdef EC_CAPTURE
struct capture {
    uint32_t id,len,count;
    uint8_t original[FRAME_MAX];
    uint8_t packets[FRAG_MAX][32];
};
volatile struct capture ec_capture;
volatile uint32_t ec_fault; // 1 = fail second packet, 2 = slow worker, 3 = power down
#endif

bool bridge_init_checked(void)
{
    ec_stats.cache_on=(SCB->CCR & SCB_CCR_DC_Msk)!=0;
    if (ec_stats.cache_on) return false; // this project's ETH DMA pool is not coherent
    __HAL_RCC_TIM5_CLK_ENABLE();
    TIM5->CR1=0;
    TIM5->PSC=0;
    TIM5->ARR=UINT32_MAX;
    TIM5->EGR=TIM_EGR_UG;
    TIM5->CR1=TIM_CR1_CEN;
    ec_stats.clock_hz=HAL_RCC_GetPCLK1Freq()*((RCC->D2CFGR & RCC_D2CFGR_D2PPRE1)?2:1);
#ifndef EC_LOOP
    available=xQueueCreate(DEPTH,sizeof(uint8_t));
    work=xQueueCreate(DEPTH,sizeof(uint8_t));
    if (!available || !work) return false;
    for (uint8_t i=0;i<DEPTH;i++) xQueueSend(available,&i,0);
#endif
    return true;
}

void bridge_rx(struct netif *net,struct pbuf *p)
{
    uint32_t rx=TIM5->CNT,tid;
    uint8_t h[134],idx;
    if (p->tot_len<14+ETH_PAD_SIZE) { ++ec_stats.invalid; return; }
    unsigned len=p->tot_len-ETH_PAD_SIZE;
    unsigned prefix=len<sizeof h?len:sizeof h;
    if (pbuf_copy_partial(p,h,prefix,ETH_PAD_SIZE)!=prefix) { ++ec_stats.invalid; return; }
    switch (select_frame(h,len,(const uint8_t *)&netif_ip4_addr(net)->addr,MB_PORT,&tid)) {
        case VLAN: ++ec_stats.vlan; return;
        case FRAGMENT: ++ec_stats.fragment; return;
        case INVALID: ++ec_stats.invalid; return;
        case LARGE: ++ec_stats.large; return;
        case SKIP: return;
        case MATCH: break;
    }
    ++ec_stats.selected;
    ec_mark(1,1); ec_mark(1,0);
#ifdef EC_LOOP
    if (published-released>=DEPTH) { ++ec_stats.overflow; return; }
    __DMB();
    idx=published%DEPTH;
#else
    if (xQueueReceive(available,&idx,0)!=pdPASS) { ++ec_stats.overflow; return; }
#endif
    struct slot *b=pool+idx;
    if (pbuf_copy_partial(p,b->frame,len,ETH_PAD_SIZE)!=len) {
#ifndef EC_LOOP
        xQueueSend(available,&idx,0);
#endif
        ++ec_stats.invalid;
        --ec_stats.selected;
        return;
    }
    b->s=(struct sample){.id=ec_stats.selected,.tid=tid,.len=len,.rx=rx};
#ifdef EC_LOOP
    b->s.queued=TIM5->CNT;
    __DMB();
    published++;
    unsigned used=published-released;
    if (used>ec_stats.peak) ec_stats.peak=used;
#ifdef EC_ZEPHYR
    ec_notify();
#endif
#else
    taskENTER_CRITICAL();
    b->s.queued=TIM5->CNT;
    if (xQueueSend(work,&idx,0)!=pdPASS) {
        xQueueSend(available,&idx,0);
        ++ec_stats.overflow;
    }
    unsigned used=uxQueueMessagesWaiting(work);
    if (used>ec_stats.peak) ec_stats.peak=used;
    taskEXIT_CRITICAL();
#endif
}

// HAL calls this immediately before CSTART. Register reads never arm it.
void latency_spi_start(void)
{
    if (first_spi) {
        first_spi->spi=TIM5->CNT;
        first_spi=NULL;
    }
}

static bool session(void)
{
    if (!ec_stats.armed && ec_key.commit==0x4b455931u) {
        __DMB();
        uint8_t any=0;
        for (unsigned i=0;i<16;i++) {
            key[i]=ec_key.bytes[i];
            any|=key[i];
            ec_key.bytes[i]=0;
        }
        ec_key.commit=0;
        if (any) ec_stats.armed=1;
    }
    return ec_stats.armed==1;
}

static bool ready;
static void process(struct slot *b)
{
    struct sample *s=&b->s;
    if (!session()) { ++ec_stats.no_key; s->result=1; return; }
    if (sequence==UINT32_MAX) {
        ec_stats.armed=2;
        ++ec_stats.aead_error;
        s->result=2;
        return;
    }
    ++sequence; // consumed even on encryption failure or partial transmission
    ec_mark(2,1);
    s->start=TIM5->CNT;
    bool ok=seal_frame(key,sequence,b->frame,s->len,msg);
    s->end=TIM5->CNT;
    ec_mark(2,0);
    if (!ok) { ++ec_stats.aead_error; s->result=2; return; }
    unsigned n=s->len+AAD+TAG;
#ifdef EC_CAPTURE
    ec_capture.id=s->id;
    ec_capture.len=s->len;
    ec_capture.count=0;
    memcpy((void *)ec_capture.original,b->frame,s->len);
    if (ec_fault==2) vTaskDelay(pdMS_TO_TICKS(250));
    if (ec_fault==3) {
        radio_off();
        ready=false;
        goto fail;
    }
#endif
    if (!ready) ready=radio_board_init() && radio_init();
    if (!ready) goto fail;
    for (unsigned i=0;i<(n+CHUNK-1)/CHUNK;i++) {
        uint8_t packet[32];
        if (!fragment(msg,n,i,packet)) goto fail;
#ifdef EC_CAPTURE
        if (ec_fault==1 && i==1) goto fail;
        memcpy((void *)ec_capture.packets[i],packet,32);
        ec_capture.count=i+1;
#endif
        if (!i) first_spi=s;
        ec_mark(3,1);
        ok=radio_transmit(packet,32);
        ec_mark(3,0);
        first_spi=NULL;
        if (!ok) goto fail;
        s->tx=TIM5->CNT;
        ++s->sent;
        ++ec_stats.packets;
    }
    ++ec_stats.ok;
    return;
fail:
    if (ready) radio_off();
    ready=false;
    ++ec_stats.failed;
    s->result=3;
}

#ifdef EC_LOOP
void ec_consume(void)
{
    if (published==released) return;
    __DMB();
    struct slot *b=&pool[released%DEPTH];
    process(b);
    ec_log[ec_stats.done%HISTORY]=b->s;
    ++ec_stats.done;
    __DMB();
    released++;
}
void ec_radio_ready(void) { ready=true; }
#else
void radio_task(void *argument)
{
    (void)argument;
    vTaskDelay(pdMS_TO_TICKS(110));
    ready=radio_board_init() && radio_init();
    for (;;) {
        uint8_t idx;
        if (xQueueReceive(work,&idx,portMAX_DELAY)!=pdPASS) continue;
        process(pool+idx);
        ec_log[ec_stats.done%HISTORY]=pool[idx].s;
        ++ec_stats.done;
        xQueueSend(available,&idx,0);
    }
}
#endif
