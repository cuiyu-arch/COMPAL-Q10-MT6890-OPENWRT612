"""Test compiled control functions against simulated DMA, not a real modem.

Pass the patched Lab88 kernel tree and optionally a Lab87 tree to compare.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys

def block(code, begin, end):
    i = code.index(begin)
    return code[i:code.index(end, i)]

def run(tree, old):
    p = Path(tree) / 'drivers/net/q10ppe'
    init = (p/'q10-init.inc').read_text()
    usb = (p/'usb.inc').read_text()
    assert ('schedule_delayed_work(&qwork, HZ)' in block(
        init, 'static int qprobe(', 'static const struct of_device_id')) == (not old)
    code = r"""
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <errno.h>
#include <assert.h>
#include <string.h>
typedef uint8_t u8;
typedef uint32_t u32;
struct work_struct { int dummy; };
#define READ_ONCE(v) (v)
#define WRITE_ONCE(v,x) ((v)=(x))
#define smp_store_release(v,x) (*(v)=(x))
#define static_branch_unlikely(p) (*(p))
#define static_branch_disable(p) (*(p)=false)
#define spin_lock_bh(p) ((void)0)
#define spin_unlock_bh(p) ((void)0)
#define mutex_lock(p) ((void)0)
#define mutex_unlock(p) ((void)0)
#define atomic64_read(p) (*(p))
#define atomic64_inc(p) (++*(p))
#define dma_wmb() ((void)0)
#define dma_rmb() ((void)0)
#define synchronize_net() ((void)0)
#define nf_unregister_net_hooks(...) ((void)0)
#define schedule_delayed_work(...) (++queued)
#define pr_info(...) ((void)0)
#define pr_warn(...) ((void)0)
#define pr_err(...) ((void)0)
static u32 read_reg(void){return 0U;}
#define readl(r) read_reg()
#define writel(...) ((void)0)
#define BIT(x) (1U<<(x))
#define HZ 250
#define FOE_4TB_SIZ 4
#define INVALID 0
#define BIND 2
#define FIN 3
#define for_each_set_bit(k,b,n) for(k=0;k<(n);k++) if ((b)[k])
#define __clear_bit(k,b) ((b)[k]=false)
#define ether_addr_equal(a,b) (!memcmp(a,b,6))
#define ether_addr_copy(a,b) memcpy(a,b,6)
struct q51_id { u32 tuple; };
struct q51_usb { struct q51_id id; u32 path,cookie; u8 mac[6]; bool gone,handoff; u32 until; };
struct info { u32 state; };
struct foe_entry {
 union { struct info bfib1; struct {struct info udib1;} ipv4_hnapt; };
 struct q51_id id;
};
static struct foe_entry table[4], *ppe1_foe_base=table;
static struct q51_usb q51_usb[4];
static struct {u8 addr[6];u32 until;} q55_gone[64];
static u32 q29_keys[4],q55_next,q55_left,q51_unplug,q55_skip,q52_skip,q51_changed;
static u32 jiffies,q55_retired,q52_freed,q51_retired;
static bool q51_bound[4],qactive,q87_ppe_path,q49_syn_on,qprepared,qrequested,q87_wanted;
static int qphase=1,qerr,q48_rate,q33_profile,tries,qmd,qbad,qbid,qnonhost,qif=1;
static unsigned q88_residual,queued,base_starts,edma_starts;
static bool ready,valid_owner=true;
static bool q10_med_ready(void) {return ready;}
static bool qring_valid(void) {return ready;}
static bool q51_same(int k,struct q51_usb *u){return valid_owner;}
static bool q51_id_read(struct q51_id *id,struct foe_entry *entry){*id=entry->id;return true;}
#define ppe_init_mod(d) (base_starts++,0)
#define q33_set(m) (0)
#define qalloc(d) (0)
#define qstart() (edma_starts++)
"""
    code += block(usb, 'static void q55_retire(', 'void q10_wifi_station(')
    code += block(init, 'static int q87_detach(', '/* No register reads')
    code += block(init, 'static void q87_prepare(', 'static int qprobe(')
    code += r"""
int main(void){
 qcheck(NULL);
 assert(!base_starts && !edma_starts);
 ready=true;
 qcheck(NULL);
 if (OLD) {
  assert(!qprepared && !queued && !base_starts);
  puts("Lab87 reproduced: no preparation without a hardware request");
 } else {
  assert(qprepared && base_starts==1 && queued==2 && !q87_ppe_path && !edma_starts);
 }
 qmd=1100;
 qcheck(NULL);
 assert(!edma_starts);
 q87_wanted=true;
 qcheck(NULL);
 assert(qphase==2 && !edma_starts && base_starts==1);
 q87_ppe_path=qrequested=true;
 assert(!q87_detach());
 qcheck(NULL);
 assert(!edma_starts && !q87_ppe_path);
 q87_wanted=qrequested=q87_ppe_path=true;
 qcheck(NULL);
 assert(qphase==4 && qactive && edma_starts==1);
 q51_bound[0]=true;
 q29_keys[0]=q51_usb[0].cookie=22;
 q51_usb[0].id.tuple=table[0].id.tuple=7;
 table[0].bfib1.state=BIND;
 qactive=false;
 if (OLD) {
  assert(q87_detach()==-EAGAIN && table[0].bfib1.state==BIND && q87_ppe_path);
  puts("Lab87 reproduced: qactive=0 prevents retirement of verified BIND");
  return 0;
 }
 ready=false;
 assert(q87_detach()==-EAGAIN && table[0].bfib1.state==BIND);
 ready=true;valid_owner=false;
 assert(q87_detach()==-EAGAIN && q88_residual==1 && q51_bound[0]);
 valid_owner=true; table[0].id.tuple=8;
 assert(q87_detach()==-EAGAIN && table[0].bfib1.state==BIND && q51_bound[0]);
 table[0].id.tuple=7;table[1].bfib1.state=FIN;
 assert(q87_detach()==-EAGAIN && table[0].bfib1.state==INVALID && q52_freed==1);
 assert(table[1].bfib1.state==FIN && q87_ppe_path && q88_residual==1);
 table[1].bfib1.state=INVALID;
 assert(!q87_detach() && !q87_ppe_path && !q88_residual && !qrequested && !q87_wanted);
 for(int i=0;i<100;i++) { qcheck(NULL);assert(!q87_detach()); }
 assert(edma_starts==1 && base_starts==1);
 puts("PASS Lab88 early preparation, cancel, fault handoff, foreign FIN, repeated detach");
}
"""
    with TemporaryDirectory() as tmp:
        exe = Path(tmp)/'check'
        subprocess.run(['gcc','-O2','-Wall','-Werror',f'-DOLD={int(old)}','-x','c','-','-o',str(exe)],
                       input=code.encode(),check=True)
        subprocess.run([exe],check=True)

if len(sys.argv) > 2:
    run(sys.argv[2], True)
run(sys.argv[1], False)
