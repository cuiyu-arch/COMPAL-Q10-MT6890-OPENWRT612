/* Reproduce classification only, after the live IPv4 tuple checks in qflow. */
#include <stdio.h>
static void replay(void)
{
 unsigned int failures=0;
 for(unsigned int tcp=6;tcp<=8;tcp++)
 for(unsigned int state=BIND;state<=FIN;state++)
 for(unsigned int i=0;i<4;i++) {
  const unsigned int len[]={54,55,78,1414};
  struct q28_event p={.key=8992,.reason=22,.sp=10,.path=2,.state=state,
                      .tcp=tcp,.len=len[i],.flags=i==2?24:16,.pure_ack=i==0};
  struct q28_recent *s=&q28_slots[p.key];
  q30_bind(p.key,91,2,2);
  q32_track(p.key,91,20001,443,false,false);
  jiffies+=60000;
  assert(!s->valid && !s->closed);
  assert(!q28_admit(s,&p,91,jiffies,i!=0,false));
  assert(p.drop_code==Q35_CLOSED && s->serial==p.serial);
  q35_retire(s,&p,jiffies,1,2,3,4,5,false);
  long n=q28_hard;
  q28_record(&p,false);
  assert(q28_hard-n==!p.soft);
  failures+=!p.soft;
  struct q28_event miss=p;
  miss.soft=false;miss.serial=0;miss.drop_code=0;
  q35_retire(s,&miss,jiffies+1,1,2,3,4,5,true);
  assert(!miss.soft);
 }
 printf("close before first established RX: hard %u/24\n",failures);
 assert(failures==(PATCHED?0:24));
 unsigned int late=0;
 for(int i=0;i<3;i++) {
  struct q28_event p={.key=10020,.reason=22,.sp=10,.path=2,.state=BIND,
                      .tcp=3,.len=55,.flags=16};
  struct q28_recent *s=&q28_slots[p.key];
  q30_bind(p.key,31,2,2);
  q32_track(p.key,31,20002,443,false,false);
  jiffies+=60000;
  assert(q28_admit(s,&p,31,jiffies,true,true));
  p.tcp=7;
  assert(!q28_admit(s,&p,31,jiffies,true,false));
  q35_retire(s,&p,jiffies,1,2,3,4,5,false);
  assert(p.soft && s->closed && !s->valid);
  unsigned long deadline=s->drain_until;
  jiffies=deadline-1+i;
  p.soft=false;p.drop_code=0;p.serial=0;
  assert(!q28_admit(s,&p,31,jiffies,true,false));
  q35_retire(s,&p,jiffies,1,2,3,4,5,false);
  q28_record(&p,false);
  late+=!p.soft;
  assert(p.soft==(PATCHED || i==0));
  assert(s->drain_until==deadline);
  p.soft=false;
  q35_retire(s,&p,jiffies,1,2,3,4,5,true);
  assert(p.soft==(i==0));
  p.soft=false;p.drop_code=Q35_CLOSED;
  q35_retire(s,&p,jiffies,1,2,3,4,99,false);
  assert(!p.soft);
  p.serial++;
  q35_retire(s,&p,jiffies,1,2,3,4,5,false);
  assert(!p.soft);
  p.serial=s->serial;
  assert(!q28_admit(s,&p,32,jiffies,true,false) && p.drop_code==Q30_IDENTITY);
  q35_retire(s,&p,jiffies,1,2,3,4,5,false);
  assert(!p.soft);
 }
 printf("same live owner at 19.999/20/20.001 seconds: hard %u/3\n",late);
 assert(late==(PATCHED?0:2));
 assert(!q28_pending(jiffies) && !q28_burst);
}
int main(void) {replay();return 0;}
