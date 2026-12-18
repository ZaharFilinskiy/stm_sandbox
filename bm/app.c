#include "lwip/tcp.h"
#include "netif/xadapter.h"
#include "xtime_l.h"
#include "xil_printf.h"
#include "protocol.h"
#include <string.h>
#include "session.h"
static netif_input_fn original;
extern struct netif *echo_netif;
static XTime target;
static unsigned phase,requests,delay[80],seen[80];
typedef struct {XTime rx,queued; unsigned tid,len; unsigned char data[FRAME_MAX];} Job;
static Job slots[64];
static volatile unsigned head,tail,drops;
static XTime stamp(void){XTime t;XTime_GetTime(&t);return t;}
static unsigned ns(XTime t){return t*1000000000ULL/COUNTS_PER_SECOND;}
// Called from the polling loop, before ownership passes to lwIP.
static err_t tap(struct pbuf *p,struct netif *n){
 XTime rx=stamp();
 unsigned char h[134];uint32_t tid;
 pbuf_copy_partial(p,h,sizeof h,0);
 if(select_frame(h,p->tot_len,(void*)&n->ip_addr,502,&tid)==MATCH &&
    !memcmp(h+26,"\xc0\xa8\x01\xcc",4)){
  if(tid>=10000)return original(p,n);
  if(head-tail>=64)drops++;
  else{
   unsigned i=head++%64;Job *j=slots+i;
   j->rx=rx;j->len=p->tot_len;j->tid=tid;
   pbuf_copy_partial(p,j->data,j->len,0);
   j->queued=stamp();

  }
 }
 return original(p,n);
}
int transfer_data(void){
 static unsigned char msg[MSG_MAX],pkt[FRAG_MAX][32],buf[MSG_MAX],plain[FRAME_MAX];
 static Job j;
 // Absolute deadlines are checked once per pass through the main loop.
 if(target && phase<80 && stamp()>=target){
  delay[phase]=ns(stamp()-target);
  seen[phase++]=requests;
  target+=COUNTS_PER_SECOND/2;
 }
 if(head!=tail){
  unsigned i=tail%64,id=tail+1;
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
 return 0;
}
// One bench client. Reassemble fixed 12-byte FC03 requests across TCP segments.
static unsigned char q[12];
static unsigned used;
static err_t receive(void *arg,struct tcp_pcb *c,struct pbuf *p,err_t err){
 if(!p){tcp_recv(c,NULL);return tcp_close(c);}
 tcp_recved(c,p->tot_len);
 for(unsigned pos=0;pos<p->tot_len;){
  unsigned k=p->tot_len-pos;
  if(k>12-used)k=12-used;
  pbuf_copy_partial(p,q+used,k,pos);used+=k;pos+=k;
  if(used!=12)continue;
  used=0;
  unsigned char r[260];
  unsigned m=fc03(q,12,r),tid=be16(q);
  if(tid>=10000){
   if(!target)target=stamp()+COUNTS_PER_SECOND/2;
   requests++;
   if(phase>=40 && phase<80){
    XTime end=stamp()+COUNTS_PER_SECOND/250;
    while(stamp()<end){}
   }
  }
  if(!m || tcp_write(c,r,m,TCP_WRITE_FLAG_COPY)!=ERR_OK)xil_printf("FAIL TX\r\n");
  tcp_output(c);
  if(tid==13999){
   for(unsigned i=0;i<phase;i++)xil_printf("TIMER,%d,%d,%d\r\n",i,delay[i],seen[i]);
  }
 }
 pbuf_free(p);
 return ERR_OK;
}
static err_t accepted(void *arg,struct tcp_pcb *c,err_t err){
 if(!c)return ERR_VAL;
 if(ip4_addr_get_u32(&c->remote_ip)!=PP_HTONL(0xc0a801cc)){tcp_abort(c);return ERR_ABRT;}
 used=0;tcp_nagle_disable(c);tcp_recv(c,receive);return ERR_OK;
}
void print_app_header(void){xil_printf("Zynq standalone lwIP raw\r\n");}
int start_application(void){
 original=echo_netif->input;
 echo_netif->input=tap;
 struct tcp_pcb *s=tcp_new();
 if(!s||tcp_bind(s,IP_ADDR_ANY,502)!=ERR_OK)return -1;
 s=tcp_listen(s);
 if(!s)return -1;
 tcp_accept(s,accepted);
 xil_printf("READY Bare Metal timer=%d\r\n",(unsigned)COUNTS_PER_SECOND);
 return 0;
}
