static unsigned results[5000][11], rxlog[5000][2],tcplog[5000][2],txlog[5000][2],tim[80][4];
static volatile unsigned active,phase,nrx,ntcp,ntx,finished,timer_mode,nodelay;
static XTime origin;
static unsigned us(XTime t){return (t-origin)*1000000ULL/COUNTS_PER_SECOND;}
typedef struct {unsigned time;char name[12];} Event;
static Event events[100000];
static volatile unsigned ne,overflow;
void record_task(const char *name){
 if(!active)return;
 if(ne==100000){overflow++;return;}
 Event *e=&events[ne++];
 e->time=us(stamp());
 memcpy(e->name,name,configMAX_TASK_NAME_LEN);
}
static volatile unsigned tick_goal,tick_mark;
void on_tick(unsigned t){if(t==tick_goal && active)tick_mark=us(stamp());}
static void begin(void){
 taskENTER_CRITICAL();
 origin=stamp();active=1;record_task("echod");
 taskEXIT_CRITICAL();
}
static void periodic(void *unused){
 TickType_t last=xTaskGetTickCount();
 for(unsigned i=0;i<80;i++){
  tick_mark=0;tick_goal=last+configTICK_RATE_HZ/2;
  vTaskDelayUntil(&last,configTICK_RATE_HZ/2);
  unsigned t=us(stamp());
  tim[i][0]=tick_goal;tim[i][1]=tick_mark;tim[i][2]=t;tim[i][3]=ntcp;
  phase=i+1;
 }
 vTaskDelete(NULL);
}
// This timestamp is at lwIP's linkoutput boundary, before GEM DMA.
static netif_linkoutput_fn send_orig;
static err_t observe(struct netif *n,struct pbuf *p){
 unsigned char h[140];
 if(active && p->tot_len>=56 && ntx<5000){
  unsigned len=pbuf_copy_partial(p,h,sizeof h,0);
  if(be16(h+12)==0x800 && h[23]==6){
   unsigned tcp=14+(h[14]&15)*4;
   if(tcp+20<=len && be16(h+tcp)==502){
    unsigned off=tcp+4*(h[tcp+12]>>4);
    if(off+9<=len && off+9<=14+be16(h+16) && be16(h+off)<60000){
     txlog[ntx][0]=be16(h+off);txlog[ntx++][1]=us(stamp());
    }
   }
  }
 }
 return send_orig(n,p);
}
static void output(int c,void *ptr,unsigned bytes){
 char *s=ptr;
 while(bytes){int k=lwip_send(c,s,bytes>1024?1024:bytes,0);if(k<=0)return;s+=k;bytes-=k;}
}
static void dump(int c){
 active=0;
 unsigned header[]={ne,nrx,ntcp,ntx,finished,phase,overflow,drops};
 output(c,header,sizeof header);
 output(c,events,ne*sizeof(Event));
 output(c,rxlog,nrx*8);output(c,tcplog,ntcp*8);output(c,txlog,ntx*8);
 output(c,results,finished*44);output(c,tim,phase*16);
}
