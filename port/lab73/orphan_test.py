"""Fast host regression. No hardware access."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess as sp
src=Path(__file__).resolve().parent
with TemporaryDirectory() as d:
    t=Path(d)
    c=r'''
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <string.h>
typedef unsigned u32;
typedef unsigned char u8;
typedef int atomic64_t;
#define atomic64_inc(p) (++*(p))
#define HIT_BIND_FORCE_TO_CPU 3
#define Q68_ORPHAN 18
#define IPPROTO_TCP 6
#define INVALID 0
#define HZ 100
#define BIT(n) (1u << (n))
#define READ_ONCE(x) (x)
#define time_before(a,b) ((a)<(b))
#define spin_lock_bh(l) ((void)0)
#define spin_unlock_bh(l) ((void)0)
#define dma_wmb() ((void)0)
#define readl(x) 0
#define writel(x,y) ((void)0)
#define EXPORT_SYMBOL_GPL(x)
static unsigned jiffies=123;
static bool qactive=true;
static bool q10_med_ready(void){return true;}
static bool qpaused(void){return false;}
static unsigned q48_wan=2;
struct q51_id {u32 family,proto,token,rxif;};
struct foe_entry {
 union { struct {int state;} udib1,bfib1; } ipv4_hnapt;
 struct q51_id id;
};
struct q51_usb {struct q51_id id;u32 serial,path,cookie,until;bool gone,orphan;};
struct q28_event {u32 key,reason,sp,family,failure,flags,observed_serial,path,len,serial,drop_code;bool soft,v6,udp;};
static struct foe_entry ppe1_foe_base[2];
static struct q51_usb q51_usb[2];
static unsigned q29_keys[2]={12,13};
static unsigned q51_bound[2]={1,1};
#define test_bit(k,p) p[k]
#define __clear_bit(k,p) (p[k]=0)
static bool q51_same(u32 k,struct q51_usb *u){return k==0 && u->serial==1;}
static bool q51_wire(const struct q51_usb *u,const u8 *p,u32 n){return *p==77;}
static bool q51_id_read(struct q51_id *d,const struct foe_entry *f){*d=f->id;return !!f->ipv4_hnapt.bfib1.state;}
#define ETH_HLEN 14
#define Q19_MODEM_BASE 40
static struct {unsigned channel;} q28_slots[2]={{2},{3}};
static u32 get_unaligned_be16(const u8 *data){return ((u32)data[0]<<8)|data[1];}
#include "orphan.inc"
int main(){
 struct q28_event e={.reason=3,.sp=10,.family=4,.failure=5,.flags=16,.observed_serial=1,.path=2,.len=1414};
 struct foe_entry snap={.id={4,6,42}};snap.ipv4_hnapt.bfib1.state=2;
 ppe1_foe_base[0]=ppe1_foe_base[1]=snap;
 q51_usb[0]=(struct q51_usb){.serial=1,.path=2,.cookie=12,.id=snap.id};
 u8 mac=77;
 e.observed_serial=2;q73_isolate_tcp(&e,&snap,&mac);assert(!e.soft);
 e.observed_serial=1;ppe1_foe_base[0].id.token++;q73_isolate_tcp(&e,&snap,&mac);assert(!e.soft);
 ppe1_foe_base[0]=snap;mac=78;q73_isolate_tcp(&e,&snap,&mac);assert(!e.soft);
 mac=77;q73_isolate_tcp(&e,&snap,&mac);assert(e.soft && q68_retired==1 && !q29_keys[0] && !q51_bound[0]);
 assert(q29_keys[1]==13 && q51_bound[1] && ppe1_foe_base[1].ipv4_hnapt.bfib1.state==2);
 e.soft=false;q73_isolate_tcp(&e,&snap,&mac);assert(e.soft && q68_drained==1);
 e.soft=false;jiffies+=2*HZ;q73_isolate_tcp(&e,&snap,&mac);assert(!e.soft);
 /* Replay step 5, path 2, family 6, len 1386. Use a synthetic owner. */
 u8 wire[1386]={77};wire[18]=5;wire[19]=52;
 e.v6=true;e.family=6;e.len=sizeof(wire);
 snap.id.family=6;snap.id.rxif=42;
 ppe1_foe_base[0]=snap;
 q51_usb[0]=(struct q51_usb){.serial=1,.path=2,.cookie=12,.id=snap.id};
 q29_keys[0]=12;q51_bound[0]=1;
 #define CHECK_BLOCKED() do {q73_isolate_tcp(&e,&snap,wire);assert(!e.soft&&q51_bound[0]&&ppe1_foe_base[0].ipv4_hnapt.bfib1.state==2);} while(0)
 wire[0]=62;CHECK_BLOCKED();wire[0]=77;
 wire[19]++;CHECK_BLOCKED();wire[19]--;
 e.failure=4;CHECK_BLOCKED();e.failure=5;
 e.observed_serial++;CHECK_BLOCKED();e.observed_serial--;
 e.flags=0x12;CHECK_BLOCKED();e.flags=16;
 q28_slots[0].channel=3;CHECK_BLOCKED();q28_slots[0].channel=2;
 q29_keys[0]++;CHECK_BLOCKED();q29_keys[0]--;
 ppe1_foe_base[0].id.token++;CHECK_BLOCKED();ppe1_foe_base[0]=snap;
 q73_isolate_tcp(&e,&snap,wire);
 assert(e.soft&&q73_retired6==1&&!q51_bound[0]&&!q29_keys[0]);
 assert(q29_keys[1]==13&&q51_bound[1]&&ppe1_foe_base[1].ipv4_hnapt.bfib1.state==2);
 e.soft=false;q73_isolate_tcp(&e,&snap,wire);assert(e.soft&&q73_drained6==1);
 e.soft=false;jiffies+=2*HZ;q73_isolate_tcp(&e,&snap,wire);assert(!e.soft);
 assert(q10_ppe_uplink_ready(2) && !q10_ppe_uplink_ready(3));
}'''
    (t/'cases.c').write_text(c)
    sp.run(['gcc','-I',str(src),str(t/'cases.c'),'-o',str(t/'cases')],check=True)
    sp.run([str(t/'cases')],check=True)
    print('PASS IPv4 and IPv6 isolated retire, delayed drain, expiry and ownership mismatches')
