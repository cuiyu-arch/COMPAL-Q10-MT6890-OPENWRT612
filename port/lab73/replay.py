"""Exercise the actual close/retire code against RAM-backed registers. No device I/O."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run
base=Path(__file__).resolve().parent
src=(base/'q10_qdma_flow.c').read_text()
def block(a,b):
 i=src.index(a)
 return src[i:src.index(b,i)]
c=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint16_t u16, __be16;
typedef uint32_t u32, __le32, __be32;
typedef uint64_t u64, dma_addr_t;
struct nf_conntrack_tuple {int n;};
struct nf_hook_ops {int n;};
struct foe_entry { struct { u32 info_blk1, data[23]; } ipv4_hnapt; };
struct work_struct { int n; };
static struct foe_entry tbl[32768], *ppe_foe_base=tbl;
static u32 regs[0x20000/4], releases, flushes, scheduled;
static u64 now;
static int busy_once, cache_once;
#define BIT(n) (1U<<(n))
#define GENMASK(h,l) 0x3fff
#define ARRAY_SIZE(a) (sizeof(a)/sizeof((a)[0]))
#define ETH_HLEN 14
#define BITS_TO_LONGS(n) ((n)/64)
#define ETH_DATA_LEN 1500
#define READ_ONCE(v) (v)
#define WRITE_ONCE(v,x) ((v)=(x))
#define dma_rmb()
#define dma_wmb()
#define mb()
#define le32_to_cpu(v) (v)
#define timer_delete_sync(x)
#define flush_outstanding()
#define spin_lock_bh(v)
#define spin_unlock_bh(v)
#define mutex_lock(v)
#define mutex_unlock(v)
#define max_t(t,a,b) ((a)>(b)?(a):(b))
#define min_t(t,a,b) ((a)<(b)?(a):(b))
#define mod_delayed_work(a,b,c) (scheduled=(c))
#define msecs_to_jiffies(v) (v)
#define dma_free_coherent(a,b,c,d) (++releases)
#define module_put(a)
#define usleep_range(a,b) (now+=1000ULL*(a))
#define ktime_get_ns() (now)
#define NSEC_PER_MSEC 1000000
#define div_u64(a,b) ((a)/(b))
#define read_poll_timeout_atomic read_poll_timeout
#define read_poll_timeout(fn,v,cond,a,b,c,reg) ((v)=fn(reg),!(cond))
#define R(offset) regs[(offset)/4]
static u32 fe_read(unsigned int off){ if(off==0xf20 && cache_once>0){cache_once--;return 3|BIT(8);}if(off==0xe00 && busy_once>0){busy_once--;return BIT(31);}return R(off); }
static void fallback(void *a, const char *b, void *c){assert(0);}
'''
c+=block('#define FE_START','static const u8 mac_dst')
c+=block('struct flow_spec {','static u64 meter_epoch')
c+=block('static struct flow_trial {','/* Always under control')
c+='''
static void fe_write(unsigned int off,u32 v) {
 if(off==PPE0_CACHE){assert(!(R(PPE0_GLO_CFG)&PPE0_BUSY));if(v&BIT(9))flushes++;}
 R(off)=v;
}
static void account_mdma(struct uplink *f,u32 n){f->mdma_seen++;}
'''
c+=block('static bool qdma_idle','static void close_hardware')
c+=block('static u32 ring_cpu','/* Called with send_lock. Future')
c+=block('static bool owns_slot','/* Recheck the exact')
c+=(base/'drain.inc').read_text()
c+=block('static bool retire_slot','static void retire_work')
c+=r'''
static struct qdma_memory mem;
static void init(void){
 memset(regs,0,sizeof(regs));memset(&trial,0,sizeof(trial));
 releases=flushes=scheduled=0; now=10000;
 trial.table=tbl; trial.tb_base=R(PPE0_TB_BASE)=1; R(PPE0_TB_CFG)=0x27fb5;
 trial.rx_base=R(MDMA_RX_BASE)=2; trial.rx_count=R(MDMA_RX_COUNT)=4200;
 R(MDMA_RX_CPU)=3041; R(MDMA_RX_DMA)=trial.pending_mdma=3042;
 R(PPE0_CACHE)=3;R(PPE0_GLO_CFG)=0x8010020f;
 for(int i=0;i<3;i++) trial.flows[i]=&trial.initial[i];
 trial.mem=&mem;trial.count=3;trial.module_ref=true;
 trial.fault_ns=now;trial.fault_flow=1;trial.pending=true;
 const u32 keys[]={17092,19148,23260};
 for(int i=0;i<3;i++){
   struct uplink *f=trial.flows[i];
   f->key=keys[i]; f->slot=tbl+keys[i];
   f->expected.ipv4_hnapt.info_blk1=f->header=0xa1000000;
   *f->slot=f->expected; f->slot->ipv4_hnapt.info_blk1|=BIT(15);
 }
}
int main(void){
 init();trial.enabled=true;R(PPE0_GLO_CFG)=0;cache_once=1;
 assert(retire_slot(trial.flows[0],false) && trial.retire_waits==1 && trial.retire_resumed==1);
 assert(trial.flows[0]->slot_retired && trial.flows[0]->retire_attempts==1 && trial.cache_rechecks==1);
 assert(!trial.dirty && flushes==1);
 puts("PASS single-key cache barrier retry with one invalidate, no global fallback");

 init();trial.enabled=true;R(PPE0_GLO_CFG)=0;busy_once=2;
 assert(retire_slot(trial.flows[0],false) && trial.retire_waits==2 && trial.retire_resumed==1);
 assert(trial.flows[0]->slot_retired && !trial.dirty);
 init();trial.enabled=true;busy_once=0;
 assert(!retire_slot(trial.flows[0],false) && trial.retire_waits==3 && trial.retire_timeout==1);
 assert(!trial.flows[0]->retire_attempts && !flushes && tbl[17092].ipv4_hnapt.info_blk1);
 puts("PASS transient/PPE0 persistent busy during single flow teardown");

 init();R(PPE0_GLO_CFG)=0;trial.inject_sync=true;close_hardware();
 assert(trial.recovery_wait && trial.held_slots==3 && !trial.dirty && !flushes);
 retry_work(NULL);assert(trial.recovered && trial.cache_rechecks==1 && flushes==3);
 assert(trial.flows[0]->retire_attempts==1);
 init();R(PPE0_GLO_CFG)=0;R(PPE0_CACHE)=3|BIT(8);close_hardware();
 assert(trial.recovery_wait && trial.cache_waits==1 && !trial.dirty && !flushes);
 R(PPE0_CACHE)=3;retry_work(NULL);assert(trial.recovered && flushes==3);
 init();R(PPE0_GLO_CFG)=0;trial.inject_sync=true;close_hardware();
 tbl[17092].ipv4_hnapt.info_blk1=0xa1000000; retry_work(NULL);
 assert(trial.dirty && !trial.recovered && tbl[17092].ipv4_hnapt.info_blk1==0xa1000000);
 puts("PASS transient barrier, cache command busy, replacement protected");
 init();trial.cold_ring=true;
 assert(ring_cpu(0xffff,0)==4199 && ring_cpu(0xffff,1)==65535);
 assert(ring_cpu(0,1)==0 && ring_cpu(0xffff,0)==65535);
 assert(ring_cpu(4200,0)==4200);
 init();R(PPE0_GLO_CFG)=0;trial.cold_ring=true;R(MDMA_RX_CPU)=65535;
 R(MDMA_RX_DMA)=0;trial.pending=false;close_hardware();
 assert(!trial.recovery_wait && releases==1);
 puts("PASS initial sentinel, idle stop, strict ongoing validation");

 init();close_hardware();
 assert(trial.recovery_wait && trial.held_slots==3 && scheduled==100);
 for(int i=0;i<20;i++){retry_work(NULL);close_hardware();}
 assert(!releases && !flushes && trial.module_ref && trial.retry_ms==30000);
 assert(tbl[17092].ipv4_hnapt.info_blk1==0xa1008000);
 R(PPE0_GLO_CFG)&=~PPE0_BUSY; R(MDMA_RX_DMA)++;retry_work(NULL);retry_work(NULL);
 assert(trial.recovered && !trial.dirty && !trial.recovery_wait && !trial.module_ref);
 assert(releases==1 && flushes==3 && trial.flows[0]->mdma_seen==1);
 for(int i=0;i<3;i++)assert(trial.flows[i]->slot_retired);
 puts("PASS sustained busy -> held 3, then late MDMA, 3/3 retired once");
 init();close_hardware();tbl[19148].ipv4_hnapt.data[15]=1;
 R(PPE0_GLO_CFG)=0;retry_work(NULL);
 assert(trial.dirty && !trial.recovered && flushes==2 && tbl[19148].ipv4_hnapt.info_blk1);
 puts("PASS replacement mapping untouched, dirty latch");
 init();close_hardware();R(PPE0_TB_BASE)++;retry_work(NULL);
 assert(trial.pinned && trial.dirty && trial.identity_lost && !releases && !flushes);
 puts("PASS changed table blocked");
 init();R(PPE0_GLO_CFG)=0;trial.simulated_ms=6000;close_hardware();
 assert(trial.recovery_wait && !releases);
 now+=6000000000ULL;R(QDMA_CFG)=QDMA_TX_BUSY;retry_work(NULL);
 assert(trial.pinned && trial.recovery_wait && !releases);
 R(QDMA_CFG)=0;retry_work(NULL);assert(releases==1 && trial.recovered && !trial.pinned);
 puts("PASS injected quiet hold, TX busy then idle");
 init();R(PPE0_GLO_CFG)=0;trial.need_reclaim=true;close_hardware();
 assert(trial.dirty && !trial.recovered && !trial.late_reclaim);
 puts("PASS missing reclaim prevents rearm");
 init();R(PPE0_GLO_CFG)=0;trial.pending=false;close_hardware();
 assert(!trial.dirty && !trial.recovery_wait && releases==1 && flushes==3);
 puts("PASS routine close");
}
'''
with TemporaryDirectory() as tmp:
 p=Path(tmp)/'replay.c'
 p.write_text(c)
 run(['cc','-O2','-Wall','-Werror',str(p),'-o',tmp+'/test'],check=True)
 run([tmp+'/test'],check=True)
