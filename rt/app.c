#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "lwip/sockets.h"
#include "netif/xadapter.h"
#include "xtime_l.h"
#include "xil_printf.h"
#include "protocol.h"
#include <string.h>
#include "session.h"
static netif_input_fn original;
static QueueHandle_t fifo;
typedef struct {XTime rx,queued; unsigned tid,len; unsigned char data[FRAME_MAX];} Job;
static Job slots[64];
static volatile unsigned head,tail,drops;
static XTime stamp(void){XTime t;XTime_GetTime(&t);return t;}
static unsigned ns(XTime t){return t*1000000000ULL/COUNTS_PER_SECOND;}
// Called by the GEM input thread, before ownership passes to lwIP.
static err_t tap(struct pbuf *p,struct netif *n){
 XTime rx=stamp();
 unsigned char h[134];uint32_t tid;
 pbuf_copy_partial(p,h,sizeof h,0);
 if(select_frame(h,p->tot_len,(void*)&n->ip_addr,502,&tid)==MATCH &&
    !memcmp(h+26,"\xc0\xa8\x01\xcc",4)){
  if(head-tail>=64)drops++;
  else{
   unsigned i=head++%64;Job *j=slots+i;
   j->rx=rx;j->len=p->tot_len;j->tid=tid;
   pbuf_copy_partial(p,j->data,j->len,0);
   j->queued=stamp();
   xQueueSend(fifo,&i,0);
  }
 }
 return original(p,n);
}
static void worker(void *arg){
 static unsigned char msg[MSG_MAX],pkt[FRAG_MAX][32],buf[MSG_MAX],plain[FRAME_MAX];
 static Job j;
 for(unsigned id=1;id;id++){
  unsigned i;
  xQueueReceive(fifo,&i,portMAX_DELAY);
  j=slots[i];tail++;
  XTime start=stamp();
  unsigned ok=seal_frame(key,id,j.data,j.len,msg);
  XTime sealed=stamp();
  unsigned len=j.len+AAD+TAG,count=(len+23)/24;
  for(i=0;i<count;i++)ok&=fragment(msg,len,i,pkt[i]);
  XTime end=stamp();
  for(i=0;i<count;i++)memcpy(buf+24*i,pkt[i]+8,pkt[i][6]);
  ok&=open_frame(key,buf,len,plain)&&!memcmp(plain,j.data,j.len);
  // Flush only after all expected requests. UART must not block the next job.
#ifdef CCM_BENCH
  enum { N=40 };
#else
  enum { N=441 };
#endif
  static unsigned logbuf[N][11];
  unsigned row[]={id,j.tid,j.len,count,ns(j.queued-j.rx),ns(start-j.queued),ns(sealed-start),ns(end-sealed),ns(end-j.rx),drops,ok};
  if(id<=N)memcpy(logbuf[id-1],row,sizeof row);
  if(id==N)for(unsigned k=0;k<N;k++){
   xil_printf("ROW");
   for(unsigned z=0;z<11;z++)xil_printf(",%d",logbuf[k][z]);
   xil_printf("\r\n");
  }
 }
 vTaskDelete(NULL);
}
void install(struct netif *n){
 fifo=xQueueCreate(64,sizeof(unsigned));
 original=n->input;
 if(!fifo || xTaskCreate(worker,"AEAD",2048,0,1,NULL)!=pdPASS){xil_printf("FAIL heap\r\n");return;}
 n->input=tap;
}
void print_echo_app_header(void){xil_printf("FreeRTOS Zynq FC03\r\n");}
static int exact(int fd,unsigned char *p,int n){
 while(n){int k=lwip_recv(fd,p,n,0);if(k<=0)return 0;n-=k;p+=k;}return 1;
}
void echo_application_thread(void *arg){
 int s=lwip_socket(AF_INET,SOCK_STREAM,0);
 struct sockaddr_in a={0};a.sin_family=AF_INET;a.sin_port=htons(502);
 if(lwip_bind(s,(void*)&a,sizeof a)||lwip_listen(s,2)){xil_printf("FAIL bind\r\n");vTaskDelete(NULL);}
 xil_printf("READY FreeRTOS %s tick=%d timer=%d\r\n",tskKERNEL_VERSION_NUMBER,configTICK_RATE_HZ,(unsigned)COUNTS_PER_SECOND);
 for(;;){
  socklen_t l=sizeof a; int c=lwip_accept(s,(void*)&a,&l);
  if(c<0)continue;
  unsigned char q[260],r[260];
  while(a.sin_addr.s_addr==htonl(0xc0a801cc)&&exact(c,q,6)){
   unsigned n=be16(q+4);
   if(n<2||n>254||!exact(c,q+6,n))break;
   unsigned m=fc03(q,n+6,r);
   if(!m||lwip_send(c,r,m,0)!=m)break;
  }
  lwip_close(c);
 }
}

