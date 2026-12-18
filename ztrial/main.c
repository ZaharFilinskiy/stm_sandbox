#include "protocol.h"
#include <string.h>
#ifdef __ZEPHYR__
#include <zephyr/kernel.h>
#define OUT printk
static unsigned now(void){return k_cycle_get_32();}
#define NS(x) k_cyc_to_ns_floor32(x)
#elif defined(__linux__)
#include <stdio.h>
#include <time.h>
#define OUT printf
static unsigned now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (unsigned)(t.tv_sec*1000000000ULL+t.tv_nsec);}
#define NS(x) (x)
#else
#include "xtime_l.h"
#include "xil_printf.h"
#define OUT xil_printf
static unsigned now(void){XTime t;XTime_GetTime(&t);return (unsigned)t;}
#define NS(x) ((unsigned)((x)*1000000000ULL/COUNTS_PER_SECOND))
#ifdef RTOS
#include "FreeRTOS.h"
#include "task.h"
#endif
#endif
// Synthetic FC03 input. Fixed public test key, never send these buffers on air.
static unsigned char frame[66]={[12]=8,[14]=0x45,[17]=52,[23]=6,[30]=192,[31]=168,[32]=1,[33]=170,[36]=1,[37]=246,[46]=0x50,[59]=6,[60]=1,[61]=3,[65]=1};
static const unsigned char key[16]={1,2,3};
static volatile unsigned char sink[4][32];
static unsigned logdata[100][6];
// Four local slots. No artificial delay, ACK, retries or SPI.
static void radio_stub(unsigned char packets[4][32]){
 for(unsigned i=0;i<4;i++)for(unsigned j=0;j<32;j++)sink[i][j]=packets[i][j];
}
static void experiment(void){
 unsigned char msg[90],p[4][32],back[90],plain[66];
 for(unsigned id=1;id<=110;id++){
  put16(frame+54,id);
  unsigned a=now();
  int ok=seal_frame(key,id,frame,66,msg);
  unsigned b=now();
  for(unsigned i=0;i<4;i++)ok&=fragment(msg,90,i,p[i]);
  unsigned c=now();
  radio_stub(p);
  unsigned d=now();
  for(unsigned i=0;i<4;i++){
   unsigned count=i==3?18:24;
   ok&=sink[i][4]==i && sink[i][5]==4 && sink[i][6]==count;
   for(unsigned j=0;j<count;j++)back[24*i+j]=sink[i][8+j];
  }
  ok&=open_frame(key,back,90,plain)&&!memcmp(frame,plain,66);
  if(!ok){OUT("FAIL %u\r\n",id);return;}
  if(id>10){
   unsigned row[]={id-10,NS(b-a),NS(c-b),NS(d-c),NS(d-a),ok};
   memcpy(logdata[id-11],row,sizeof row);
  }
 }
 for(unsigned i=0;i<100;i++){
  unsigned *r=logdata[i];
  OUT("STUB,%u,%u,%u,%u,%u,%u\r\n",r[0],r[1],r[2],r[3],r[4],r[5]);
 }
 OUT("STUB_DONE\r\n");
}
#ifdef RTOS
static void run(void *arg){experiment();vTaskDelete(NULL);}
int main(void){xTaskCreate(run,"bench",4096,0,2,NULL);vTaskStartScheduler();return 1;}
#else
#ifdef __ZEPHYR__
K_SEM_DEFINE(event,0,1);
static volatile unsigned stamp,seq;
static void tick(struct k_timer *t){stamp=now();seq++;k_sem_give(&event);}
K_TIMER_DEFINE(period,tick,NULL);
static void load(void *a,void *b,void *c){
 while(1){k_busy_wait(4000);k_msleep(7);}
}
K_THREAD_DEFINE(worker,2048,load,NULL,NULL,NULL,0,0,-1);
static void timing(void){
 static unsigned latency[80];
 k_thread_priority_set(k_current_get(),2);
 k_timer_start(&period,K_MSEC(500),K_MSEC(500));
 for(unsigned i=0;i<80;i++){
  k_sem_take(&event,K_FOREVER);
  unsigned end=now();
  if(seq!=i+1){OUT("FAIL timer\n");return;}
  latency[i]=NS(end-stamp);
  if(i==39)k_thread_start(worker);
 }
 k_timer_stop(&period);
 k_thread_abort(worker);
 for(unsigned i=0;i<80;i++)OUT("TIMER,%u,%u\n",i+1,latency[i]);
 OUT("TIMER_DONE\n");
}
#endif

int main(void){experiment();
#ifdef __ZEPHYR__
 timing();
#endif
 return 0;}
#endif


