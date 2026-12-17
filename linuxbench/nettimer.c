#define _GNU_SOURCE
#include <sys/timerfd.h>
#include <poll.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "protocol.h"
#define OK(x) do{if(!(x)){perror(#x);exit(1);}}while(0)
static long long ns(void){
 struct timespec t;
 clock_gettime(CLOCK_MONOTONIC,&t);
 return t.tv_sec*1000000000LL+t.tv_nsec;
}
// Single event loop. Only actual Modbus requests trigger additional work.
int main(int argc,char **argv){
 int s=socket(AF_INET,SOCK_STREAM,0),one=1;
 struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(502)};
 struct in_addr peer;
 OK(argc==3 && inet_pton(AF_INET,argv[1],&a.sin_addr)==1 && inet_pton(AF_INET,argv[2],&peer)==1);
 setsockopt(s,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
 OK(!bind(s,(void*)&a,sizeof a) && !listen(s,1));
 socklen_t n=sizeof a;
 int c=accept(s,(void*)&a,&n);
 OK(c>=0 && a.sin_addr.s_addr==peer.s_addr);
 int timer=timerfd_create(CLOCK_MONOTONIC,0);
 struct pollfd p[2]={{timer,POLLIN,0},{c,POLLIN,0}};
 long long target=ns()+500000000;
 struct itimerspec it={{0,500000000},{target/1000000000,target%1000000000}};
 OK(!timerfd_settime(timer,TFD_TIMER_ABSTIME,&it,NULL));
 puts("load,delay_ns,deadline_ns,requests");
 unsigned tick=0,requests=0;
 while(1){
  OK(poll(p,2,3000)>0);
  if(p[0].revents){
   uint64_t count;
   OK(read(timer,&count,sizeof count)==sizeof count && count==1);
   long long delay=ns()-target;
   printf("%d,%lld,%lld,%u\n",tick>=40,delay,target,requests);
   fflush(stdout);
   target+=500000000;
   if(++tick==80){struct itimerspec off={0};timerfd_settime(timer,0,&off,NULL);}
  }
  if(p[1].revents){
   unsigned char q[12],r[260];
   ssize_t k=recv(c,q,sizeof q,MSG_WAITALL);
   if(!k)return tick==80?0:1;
   OK(k==12);
   if(tick>=40 && tick<80){
    long long end=ns()+4000000;
    while(ns()<end){}
   }
   size_t len=fc03(q,12,r);
   OK(len && send(c,r,len,MSG_NOSIGNAL)==len);
   requests++;
  }
 }
}
