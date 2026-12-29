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
struct q51_id {u32 family,proto,token;};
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
#include "orphan.inc"
int main(){
 struct q28_event e={.reason=3,.sp=10,.family=4,.failure=5,.flags=16,.observed_serial=1,.path=2,.len=1414};
 struct foe_entry snap={.id={4,6,42}};snap.ipv4_hnapt.bfib1.state=2;
 ppe1_foe_base[0]=ppe1_foe_base[1]=snap;
 q51_usb[0]=(struct q51_usb){.serial=1,.path=2,.cookie=12,.id=snap.id};
 u8 mac=77;
 e.observed_serial=2;q68_isolate4(&e,&snap,&mac);assert(!e.soft);
 e.observed_serial=1;ppe1_foe_base[0].id.token++;q68_isolate4(&e,&snap,&mac);assert(!e.soft);
 ppe1_foe_base[0]=snap;mac=78;q68_isolate4(&e,&snap,&mac);assert(!e.soft);
 mac=77;q68_isolate4(&e,&snap,&mac);assert(e.soft && q68_retired==1 && !q29_keys[0] && !q51_bound[0]);
 assert(q29_keys[1]==13 && q51_bound[1] && ppe1_foe_base[1].ipv4_hnapt.bfib1.state==2);
 e.soft=false;q68_isolate4(&e,&snap,&mac);assert(e.soft && q68_drained==1);
 e.soft=false;jiffies+=2*HZ;q68_isolate4(&e,&snap,&mac);assert(!e.soft);
 assert(q10_ppe_uplink_ready(2) && !q10_ppe_uplink_ready(3));
}'''
    (t/'cases.c').write_text(c)
    sp.run(['gcc','-I',str(src),str(t/'cases.c'),'-o',str(t/'cases')],check=True)
    sp.run([str(t/'cases')],check=True)
    print('IPv4 retirement, identity mismatch, drain timeout and channel gates OK')
    script=(src/'q10-qdma-flow').read_text()
    script=script[script.index('lease='):script.index('    stop) rm')]
    script=script.replace('/tmp/',str(t)+'/').replace('now=$(cut -d. -f1 /proc/uptime)','now=$clock')
    script=script.replace('case "\x24{1:-status}" in','healthy(){ channel=2; }\nlogger(){ :; }\ncase "$1" in')
    (t/'test.sh').write_text('set -eu\nproc=mock\nclock=$2\ncat(){ command cat snapshot; }\n'+script+'esac\n')
    lease=t/'q10-qdma-auto'
    status='enabled=0 observing=0 pinned=0 reason=simulated-timeout-after-submit channel=2\nautomatic=1 selected=4 published_total=4 retired_total=4\nqdma_idle=1 ppe0_busy=0\n'
    def tick(clock,txt=status):
        (t/'snapshot').write_text(txt)
        sp.run(['sh','test.sh','watch',str(clock)],cwd=t,check=True)
    lease.write_text('160 0 0 2\n')
    tick(110)
    assert lease.read_text().strip()=='160 0 113 2'
    tick(113)
    assert (t/'mock').read_text()=='auto 2 47'
    assert lease.read_text().strip()=='160 1 0 2'
    for txt in [status.replace('retired_total=4','retired_total=3'),status.replace('pinned=0','pinned=1'),status.replace('busy=0','busy=1')]:
        lease.write_text('160 0 113 2\n')
        tick(114,txt)
        assert not lease.exists() and (t/'mock').read_text()=='stop'
    lease.write_text('160 2 113 2\n')
    tick(114)
    assert not lease.exists() and (t/'mock').read_text()=='stop'
    print('Recovery cooldown, deadline, pin, busy, cleanup and retry cap OK')
