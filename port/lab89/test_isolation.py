"""Exercise compiled production flow decisions with RAM in place of DMA."""
from pathlib import Path
import sys, subprocess, tempfile
p=Path(sys.argv[1])/'drivers/net/q10ppe'
def part(file,start,stop):
    s=(p/file).read_text()
    i=s.index(start)
    return s[i:s.index(stop,i+len(start))]
def func(file,name):
    return part(file,name,'\n}')+'\n}\n'
pre=r"""
#include <arpa/inet.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;
typedef long atomic64_t;
#define atomic64_inc(p) (++*(p))
#define atomic64_read(p) (*(p))
#define HZ 250
#define ETH_ALEN 6
#define ETH_HLEN 14
#define ETH_P_IP 0x800
#define ETH_P_IPV6 0x86dd
#define IP_CT_DIR_ORIGINAL 0
#define IP_CT_DIR_REPLY 1
#define NFPROTO_IPV4 2
#define NFPROTO_IPV6 10
#define HIT_BIND_FORCE_TO_CPU 22
#define Q19_MODEM_BASE 40
#define FOE_4TB_SIZ 4
#define BIT(i) (1U<<(i))
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x,v) ((x)=(v))
#define TCP_CONNTRACK_FIN_WAIT 4
#define TCP_CONNTRACK_CLOSE_WAIT 7
#define DEFINE_SPINLOCK(k) int k __attribute__((unused))
#define time_before(x,y) ((long)((x)-(y))<0)
#define time_after_eq(x,y) (!time_before(x,y))
#define spin_lock_bh(p) ((void)0)
#define spin_unlock_bh(p) ((void)0)
#define dma_rmb() ((void)0)
#define dma_wmb() ((void)0)
#define test_bit(i,a) ((a)[i])
#define __clear_bit(i,a) ((a)[i]=false)
#define ether_addr_equal(a,b) (!memcmp(a,b,ETH_ALEN))
#undef static_assert
#define static_assert(x) _Static_assert((x), "size")
#define __be32 uint32_t
static unsigned long jiffies=6000,q29_heartbeat=6000;
static bool qactive=true,qpause,ready=true,broken;
static u32 q48_wan=2,ctrl=1,writes;
static bool q10_med_ready(void){return ready;}
#define readl(r) (broken && writes?~0U:ctrl)
#define writel(v,r) (writes++,ctrl=(v))
enum {INVALID,UNBIND,BIND,FIN};
struct nf_conntrack_tuple {
 struct endpoint {u16 l3num; u8 protonum; struct {u16 all;} u; union {u32 ip,ip6[4];} u3;} src,dst;
};
struct nf_conn {struct {struct nf_conntrack_tuple tuple;}tuplehash[2];};
static u32 get_unaligned_be32(const u8 *p){u32 n;memcpy(&n,p,4);return ntohl(n);}
static u16 get_unaligned_be16(const u8 *p){u16 n;memcpy(&n,p,2);return ntohs(n);}
static long qbad,qbid,qnonhost,q31_stalls,q43_repeat_ack;
"""
pre+=part('tail.inc','enum q30_reason','static void q30_bind')
pre+=part('tail.inc','static atomic64_t q28_fin','/* The first close')
pre+=func('tail.inc','static void q28_record(')
pre+=part('usb.inc','struct q51_id {','static DECLARE_BITMAP')
pre+=r"""
static bool q51_bound[4];
static u32 q29_keys[4],q31_rx[4];
struct foe_entry {struct {union {struct {int state;} bfib1,udib1;};} ipv4_hnapt; struct q51_id id;};
static struct foe_entry table[4],*ppe1_foe_base=table;
static bool q51_id_read(struct q51_id *id,const struct foe_entry *e) {
 *id=e->id;return e->ipv4_hnapt.bfib1.state>=BIND;
}
static long q32_lost,q29_return,q33_retry_sw,q32_wait_timeout,q71_tcp_timeout,
 q71_udp_timeout,q71_expired,q71_generation,q71_cancelled,q32_wait_cancel,q29_wait;
static u32 q48_generation,q33_profile=7;
"""
pre+=part('arbitrate.inc','struct q31_watch {','static atomic64_t q31_stalls')
pre+=func('arbitrate.inc','static bool q31_observe(')
pre+=part('arbitrate.inc','struct q29_slot {','static struct q29_slot q29_slots')
pre+=func('arbitrate.inc','static bool q29_reserve(')
pre+=func('q10-edma.inc','static bool qpaused(')
pre+=func('usb.inc','static bool q51_same(')+func('usb.inc','static bool q51_wire(')
pre+=(p/'isolate.inc').read_text()
test=r"""
static struct nf_conn ct;
static struct q28_event rx;
static u8 packet[66]={2,0,0,0,0,1,0,0,0,0,0,0,8,0,0x45,0,0,52,0,0,0,0,64,6,0,0,0,0,0,8,0,0,0,9,1,187,4,0};
static struct foe_entry snap;
static void seed(void){
 q51_usb[1]=(struct q51_usb){.id={.a={8,9},.wan=7,.ports=443U<<16|1024,
  .wan_ports=443U<<16|5000,.proto=IPPROTO_TCP,.family=4,.rxif=42},.serial=55,.cookie=23,.path=2};
 memcpy(q51_usb[1].mac,packet,6);
 q28_slots[1]=(struct q28_recent){.owner=true,.valid=true,.path=2,.key=1,.serial=55,.cookie=23,.channel=2};
 q29_keys[1]=23;q51_bound[1]=true;q31_rx[1]=100;
 table[1].id=q51_usb[1].id;table[1].ipv4_hnapt.bfib1.state=BIND;snap=table[1];
 table[2].ipv4_hnapt.bfib1.state=BIND;q29_keys[2]=24;q51_bound[2]=true;
 rx=(struct q28_event){.serial=0,.observed_serial=55,.family=4,.path=2,.tcp=3,
  .key=1,.failure=8,.flags=16,.len=66,.ip_bytes=52,.reason=22,.sp=10};
 writes=0;ctrl=1;broken=false;ready=true;
}
static void other(void) {
 assert(table[2].ipv4_hnapt.bfib1.state==BIND && q29_keys[2]==24 && q51_bound[2]);
}
int main(void){
 (void)q28_fin;(void)q43_ack;(void)q43_extended;(void)q43_late_data;(void)q43_seq_repeat;(void)q53_race6;
 struct nf_conntrack_tuple *o=&ct.tuplehash[0].tuple,*r=&ct.tuplehash[1].tuple;
 struct q31_watch w={0};
 o->src.l3num=r->src.l3num=NFPROTO_IPV4;
 o->dst.protonum=r->dst.protonum=IPPROTO_TCP;
 o->src.u.all=htons(1024);r->dst.u.all=htons(5000);
 o->dst.u.all=r->src.u.all=htons(443);
 o->src.u3.ip=htonl(9);o->dst.u3.ip=r->src.u3.ip=htonl(8);r->dst.u3.ip=htonl(7);
 seed();
 assert(!q31_observe(&w,1,2,100,10,true));
 assert(!q31_observe(&w,1,2,100,20,true));
 assert(!q31_observe(&w,1,2,100,30,true));
 assert(!q31_observe(&w,1,2,100,3009,true));
 assert(q31_observe(&w,1,2,100,3010,true));
 assert(!q31_observe(&w,1,2,100,3011,true));
 assert(!q31_observe(&w,1,2,101,6012,true));
 assert(!q31_observe(&w,1,2,101,9013,false));
 assert(q31_stalls==1 && !qpaused());
 assert(!q89_stall(1,23,101,&ct) && !q89_stall(1,22,100,&ct));
 r->dst.u3.ip=htonl(10);assert(!q89_stall(1,23,100,&ct));r->dst.u3.ip=htonl(7);
 assert(!writes && q89_stall(1,23,100,&ct) && writes==2);
 assert(!q29_keys[1] && !q51_bound[1] && q51_usb[1].isolated && !qpaused());
 struct q29_slot slot={.cookie=23,.stage=Q29_BOUND,.key=1};
 assert(!q29_reserve(&slot,23,100,true,false,false) && slot.stage==Q29_SOFTWARE);
 other();
 for(int i=0;i<3000;i++) {
  seed();
  for(int j=0;j<14;j++) {
   rx.soft=false;rx.drop_code=0;
   q89_reject(&rx,&snap,packet);
   q28_record(&rx,false);
   assert(rx.soft && rx.drop_code==Q89_LOCAL && writes==2 && !qpaused());other();
  }
 }
 assert(q89_rejects==3000 && q89_late==39000 && q28_soft==42000 &&
        !q28_hard && !q30_cooldowns && !q50_fault_count);
 /* IPv6 with no address or port translation. */
 seed();
 u8 pkt6[86]={0};
 memcpy(pkt6,packet,6);pkt6[12]=0x86;pkt6[13]=0xdd;pkt6[14]=0x60;pkt6[20]=6;
 pkt6[19]=32;memcpy(pkt6+54,packet+34,4);
 o->src.l3num=r->src.l3num=NFPROTO_IPV6;r->dst.u.all=o->src.u.all;
 q28_slots[1].v6=true;q51_usb[1].id.family=6;
 for(int j=0;j<8;j++){
   u32 a=(0x20010000U+j), net=htonl(a);
   q51_usb[1].id.a[j]=a;memcpy(pkt6+22+4*j,&net,4);
   if(j<4) o->dst.u3.ip6[j]=r->src.u3.ip6[j]=net;
   else o->src.u3.ip6[j-4]=r->dst.u3.ip6[j-4]=net;
 }
 assert(q89_tuple(&q51_usb[1].id,&ct));r->dst.u3.ip6[3]++;
 assert(!q89_tuple(&q51_usb[1].id,&ct));
 table[1].id=q51_usb[1].id;snap=table[1];rx.family=6;rx.v6=true;rx.len=86;rx.ip_bytes=72;
 pkt6[53]^=1;q89_reject(&rx,&snap,pkt6);assert(!rx.soft && !writes);
 pkt6[53]^=1;q89_reject(&rx,&snap,pkt6);q28_record(&rx,false);other();
 assert(rx.soft && !qpaused() && q89_rejects==3001 && !q28_hard);
 puts("PASS IPv6 wire and reply fields, real drop accounting, no global cooldown");
 for(int n=0;n<15;n++){
  seed();
  switch(n){
   case 0: rx.observed_serial++;break; case 1: rx.path++;break;case 2: q29_keys[1]++;break;
   case 3: table[1].id.wan++;break;case 4: q51_usb[1].mac[1]++;break;
   case 5: snap.id.ports++;break;case 6: rx.drop_code=Q30_IDENTITY;break;
   case 7: rx.flags=2;break;case 8: rx.udp=true;break;case 9: rx.len--;break;
   case 10: q51_bound[1]=false;break;case 11: ready=false;break;
   case 12: ctrl=~0U;break;case 13: rx.failure=5;break;case 14: rx.sp=0;break;
  }
  q89_reject(&rx,&snap,packet);
  assert(!rx.soft && !writes && table[1].ipv4_hnapt.bfib1.state==BIND);other();
 }
 seed();q89_reject(&rx,&snap,packet);jiffies+=2*HZ;
 rx.soft=false;rx.drop_code=0;q89_reject(&rx,&snap,packet);assert(!rx.soft);
 seed();broken=true;q89_reject(&rx,&snap,packet);assert(!rx.soft && qpaused() && q89_cache_fault==1);other();
 q89_cache_fault=0;qbid=1;assert(qpaused());qbid=0;q28_hard=1;assert(qpaused());
 puts("PASS per-connection timeout, verified fallback, 42000 rejects, stale owner, expiry, fail-closed MMIO and BID");
}
"""
with tempfile.TemporaryDirectory() as d:
    binary=Path(d)/'test'
    subprocess.run(['gcc','-std=gnu11','-O2','-Wall','-Werror','-x','c','-','-o',binary],
                   input=(pre+test).encode(),check=True)
    subprocess.run([binary],check=True)
