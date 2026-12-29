/* Exercise the exact grace.inc implementation in a small host harness. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <limits.h>
#define HZ 100
#define READ_ONCE(v) (v)
#define time_after_eq(a,b) ((long)((a)-(b))>=0)
#define time_before(a,b) (!time_after_eq(a,b))
typedef unsigned int u32;
typedef long atomic64_t;
#define atomic64_inc(v) ++*(v)
static u32 q48_generation=7;
struct tcphdr {unsigned ack,fin,rst,syn,doff;};
struct q29_slot {u32 cookie,generation,stage,large_up; bool retried,extended; unsigned long expires;};
enum {Q29_EMPTY,Q29_WAIT,Q29_BOUND,Q29_SOFTWARE};
#include "grace.inc"
int main(void) {
 struct tcphdr th={.ack=1,.doff=5};
 struct q29_slot s={.cookie=10,.generation=7,.stage=Q29_WAIT,.expires=300};
 struct q29_slot orig=s;
 #define run(now) q71_extend(&s,10,(now),true,false,&th,20,240,true)
 assert(!run(299UL));
 assert(run(360UL)&&s.expires==660&&s.extended);
 assert(!run(661UL));
 s=orig;assert(run(410UL));
 s=orig;assert(!run(1200UL));
 s=orig;s.cookie++;assert(!run(400UL));
 s=orig;s.generation++;assert(!run(400UL));
 s=orig;s.stage=Q29_BOUND;assert(!run(400UL));
 s=orig;s.stage=Q29_SOFTWARE;assert(!run(400UL));
 s=orig;s.retried=true;assert(!run(400UL));
 s=orig;s.large_up=4;assert(!run(400UL));
 s=orig;assert(!q71_extend(&s,10,400,true,false,&th,20,40,true));
 assert(!q71_extend(&s,10,400,false,false,&th,20,200,true));
 assert(!q71_extend(&s,10,400,true,true,&th,20,200,true));
 assert(!q71_extend(&s,10,400,true,false,&th,20,200,false));
 th.fin=1;assert(!run(400UL));th.fin=0;
 th.rst=1;assert(!run(400UL));th.rst=0;
 th.syn=1;assert(!run(400UL));th.syn=0;
 q71_grace=0;assert(!run(400UL));
 q71_grace=6;s.expires=ULONG_MAX-3;assert(run(5UL)&&s.expires==605);
 assert(q71_extended==3);
 puts("Grace rules, timing, bypass, lifecycle and wraparound passed");
}
