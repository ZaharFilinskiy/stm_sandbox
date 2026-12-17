#define _GNU_SOURCE
#include <arpa/inet.h>
#include <net/if.h>
#include <netpacket/packet.h>
#include <net/ethernet.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <unistd.h>
#include "protocol.h"

#define CHECK(x) do {if(!(x)){perror(#x);exit(1);}}while(0)
typedef unsigned long long stamp;
static stamp now(void){
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC,&t));
    return t.tv_sec*1000000000ULL+t.tv_nsec;
}
#ifdef PROFILE
#include <sys/resource.h>
// Sample thread clocks externally so blocked time isn't charged as CPU time.
static pthread_t threads[3];
static void *monitor(void *unused){
    clockid_t clocks[3];
    for(int i=0;i<3;i++) CHECK(!pthread_getcpuclockid(threads[i],&clocks[i]));
    FILE *out=fopen("cpu.csv","w");
    CHECK(out);
    fprintf(out,"ns,cpu0_busy,cpu0_total,cpu1_busy,cpu1_total,server_ns,rx_ns,crypto_ns,voluntary,involuntary\n");
    for(;;){
        FILE *f=fopen("/proc/stat","r");
        CHECK(f);
        char line[512];
        CHECK(fgets(line,sizeof line,f));
        fprintf(out,"%llu",now());
        for(int i=0;i<2;i++){
            unsigned long long v[8],total=0;
            CHECK(fgets(line,sizeof line,f));
            CHECK(sscanf(line,"%*s %llu %llu %llu %llu %llu %llu %llu %llu",v,v+1,v+2,v+3,v+4,v+5,v+6,v+7)==8);
            for(int k=0;k<8;k++) total+=v[k];
            fprintf(out,",%llu,%llu",total-v[3]-v[4],total);
        }
        fclose(f);
        for(int i=0;i<3;i++){
            struct timespec t;
            CHECK(!clock_gettime(clocks[i],&t));
            fprintf(out,",%llu",t.tv_sec*1000000000ULL+t.tv_nsec);
        }
        struct rusage r;
        CHECK(!getrusage(RUSAGE_SELF,&r));
        fprintf(out,",%ld,%ld\n",r.ru_nvcsw,r.ru_nivcsw);
        fflush(out);
        usleep(100000);
    }
}
#endif
static unsigned char key[16];
static struct in_addr local,peer;
static int raw;
struct job { stamp rx,queued; unsigned tid,len; unsigned char frame[FRAME_MAX]; };
static struct job fifo[64];
static unsigned head,tail,drops;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready=PTHREAD_COND_INITIALIZER;

static void *capture(void *unused){
    unsigned char buf[2048];
    for(;;){
        ssize_t n=recv(raw,buf,sizeof buf,0);
        stamp rx=now(); // userspace RX, excludes time in kernel and NIC
        CHECK(n>=0);
        unsigned tid;
        if(select_frame(buf,n,(void*)&local,502,&tid)!=MATCH ||
           memcmp(buf+26,&peer,4)) continue;
        pthread_mutex_lock(&lock);
        if(head-tail==64) drops++;
        else {
            struct job *j=&fifo[head++%64];
            memcpy(j->frame,buf,n);
            j->len=n; j->tid=tid; j->rx=rx; j->queued=now();
            pthread_cond_signal(&ready);
        }
        pthread_mutex_unlock(&lock);
    }
}
static void *worker(void *unused){
    unsigned char msg[MSG_MAX],pkt[FRAG_MAX][32],reassembled[MSG_MAX],plain[FRAME_MAX];
#ifdef PROFILE
    FILE *events=fopen("events.csv","w");
    CHECK(events);
    fprintf(events,"id,rx_ns,queued_ns,start_ns,sealed_ns,ready_ns,verified_ns,cpu_after_verify\n");
#endif
    puts("id,tid,bytes,packets,copy_ns,queue_ns,aead_ns,prepare_ns,pre_radio_ns,drops,verified");
    for(unsigned id=1;id;id++){
        pthread_mutex_lock(&lock);
        while(head==tail) pthread_cond_wait(&ready,&lock);
        struct job j=fifo[tail++%64];
        unsigned lost=drops;
        pthread_mutex_unlock(&lock);
        stamp start=now();
        CHECK(seal_frame(key,id,j.frame,j.len,msg));
        stamp sealed=now();
        unsigned len=j.len+AAD+TAG, count=(len+CHUNK-1)/CHUNK;
        for(unsigned i=0;i<count;i++) CHECK(fragment(msg,len,i,pkt[i]));
        stamp end=now(); // no SPI or TX_DS until a radio is connected
        unsigned pos=0;
        for(unsigned i=0;i<count;i++){
            CHECK(!memcmp(pkt[i],msg+2,4) && pkt[i][4]==i && pkt[i][5]==count &&
                  pkt[i][7]==msg[0] && pkt[i][6]<=CHUNK && pos+pkt[i][6]<=len);
            memcpy(reassembled+pos,pkt[i]+8,pkt[i][6]);
            pos+=pkt[i][6];
        }
        CHECK(pos==len && open_frame(key,reassembled,len,plain) && !memcmp(plain,j.frame,j.len));
#ifdef PROFILE
        stamp verified=now();
        fprintf(events,"%u,%llu,%llu,%llu,%llu,%llu,%llu,%d\n",id,j.rx,j.queued,start,sealed,end,verified,sched_getcpu());
        fflush(events);
#endif
        printf("%u,%u,%u,%u,%llu,%llu,%llu,%llu,%llu,%u,1\n",id,j.tid,j.len,count,
          j.queued-j.rx,start-j.queued,sealed-start,end-sealed,end-j.rx,lost);
        fflush(stdout);
    }
    exit(1); // never wrap nonce
}
// Independent TCP stream parser. One packet may contain several ADUs.
static void serve(int fd){
    unsigned char q[260],r[260];
    struct timeval limit={5,0};
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit);
    for(;;){
        if(recv(fd,q,6,MSG_WAITALL)!=6) return;
        unsigned n=be16(q+4);
        if(n<2 || n>254 || recv(fd,q+6,n,MSG_WAITALL)!=n) return;
        size_t m=fc03(q,n+6,r);
        if(!m || send(fd,r,m,MSG_NOSIGNAL)!=m) return;
    }
}
int main(int argc,char **argv){
    CHECK(argc==3 && inet_pton(AF_INET,argv[1],&local)==1 && inet_pton(AF_INET,argv[2],&peer)==1);
    CHECK(getrandom(key,sizeof key,0)==sizeof key);
    raw=socket(AF_PACKET,SOCK_RAW,htons(ETH_P_IP));
    struct sockaddr_ll link={.sll_family=AF_PACKET,.sll_protocol=htons(ETH_P_IP),.sll_ifindex=if_nametoindex("eth0")};
    CHECK(link.sll_ifindex && !bind(raw,(void*)&link,sizeof link));
    int fd=socket(AF_INET,SOCK_STREAM,0),one=1;
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_port=htons(502),.sin_addr=local};
    CHECK(!bind(fd,(void*)&addr,sizeof addr) && !listen(fd,4));
    pthread_t a,b;
    CHECK(!pthread_create(&a,NULL,capture,NULL) && !pthread_create(&b,NULL,worker,NULL));
#ifdef PROFILE
    threads[0]=pthread_self(); threads[1]=a; threads[2]=b;
    pthread_t sampler;
    CHECK(!pthread_create(&sampler,NULL,monitor,NULL));
#endif
    for(;;){
        socklen_t len=sizeof addr;
        int client=accept(fd,(void*)&addr,&len);
        CHECK(client>=0);
        if(addr.sin_addr.s_addr==peer.s_addr) serve(client);
        close(client);
    }
}
