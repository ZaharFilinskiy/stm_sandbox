#include <time.h>
#include <stdio.h>
#include <stdint.h>
#include <errno.h>
static int64_t ns(void){
 struct timespec t;
 clock_gettime(CLOCK_MONOTONIC,&t);
 return t.tv_sec*1000000000LL+t.tv_nsec;
}
int main(void){
 long long results[80];
 int64_t target=ns();
 for(int i=0;i<80;i++){
  target+=500000000;
  // Under load the same thread starts work 2 ms before the deadline.
  int64_t wake=target-(i>=40?2000000:0);
  struct timespec t={wake/1000000000,wake%1000000000};
  int rc;
  do rc=clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&t,NULL);while(rc==EINTR);
  if(rc)return 1;
  if(i>=40){
   int64_t end=ns()+4000000;
   while(ns()<end){}
  }
  results[i]=ns()-target;
 }
 puts("load,delay_ns");
 for(int i=0;i<80;i++)printf("%d,%lld\n",i>=40,results[i]);
}
