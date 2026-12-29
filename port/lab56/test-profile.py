"""Test the shipped profile handler with simulated register access."""
from pathlib import Path
import subprocess,tempfile
d=Path(__file__).resolve().parent/'ppe'
a=(d/'arbitrate.inc').read_text()
i=(d/'q10-init.inc').read_text()
i=i[:i.index('static const struct proc_ops q54_ops')]+i[i.index('static ssize_t q33_write'):]
code=r"""
#include <assert.h>
#include <stdbool.h>
#include <errno.h>
#include <string.h>
#include <sys/types.h>
typedef unsigned int u32;
struct file { int dummy; };
static int q48_wan=2,paused,probe;
#define spin_lock_bh(p) mutex_lock(p)
#define spin_unlock_bh(p) mutex_unlock(p)
#define qpaused() paused
#define q54_reset(v) (probe=(v))
#define __user
#define smp_load_acquire(p) (*(p))
#define READ_ONCE(v) (v)
#define WRITE_ONCE(v,x) ((v)=(x))
#define mutex_lock(p) assert(!locked++)
#define mutex_unlock(p) assert(!--locked)
#define copy_from_user(a,b,n) (memcpy(a,b,n),0)
#define capable(c) access_ok
#define q10_med_ready() ready
#define PPE1_FOE_BND_AGE1 (&mock_tcp)
#define PPE1_FOE_BND_AGE0 (&mock_udp)
#define PPE1_FOE_BNDR (&mock_rate)
static u32 mock_rate=0xabcd001e;
static u32 mock_tcp, mock_udp, q33_profile=7;
static int locked, ready=1, qphase=4, qprepared=1, qerr, access_ok=1, fault, writes;
static u32 readl(u32 *p) {return *p;}
static void writel(u32 value,u32 *p) {
 writes++;
 if(fault && writes==2)return;
 *p=value;
}
""" + a[a.index("static inline unsigned int q33_tcp_age"):a.index("struct q31_watch {")] + i[i.index("static u32 q48_rate;"):i.index("static const struct proc_ops q33_ops")] + r"""
#define apply(s) q33_write(NULL,s,sizeof(s)-1,NULL)
int main(void){
 #define up(s) q54_write(NULL,s,sizeof(s)-1,NULL)
 assert(!probe && up("2")==-EINVAL && up("1x")==-EINVAL);
 access_ok=0; assert(up("1")==-EPERM); access_ok=1;
 paused=1;assert(up("1")==-EAGAIN);paused=0;
 q48_wan=0;assert(up("1")==-EAGAIN);q48_wan=3;
 assert(up("1\n")==2 && probe);assert(up("0")==1 && !probe);
 assert(!q48_tune(true) && mock_rate==0xabcd0008 && q48_rate==8);
 assert(!q48_tune(true) && writes==1);
 fault=1;
 assert(q48_tune(false)==-EIO && mock_rate==0xabcd0008 && q48_rate==8);
 fault=0;
 assert(!q48_tune(false) && mock_rate==0xabcd001e && q48_rate==30);
 mock_rate=0xffffffff;
 assert(q48_tune(true)==-EIO && mock_rate==0xffffffff);
 writes=0;
 mock_tcp=0xabcd0005;mock_udp=0xba980005;
 assert(apply("8")==-EINVAL && apply("10")==-EINVAL && apply("")==-EINVAL);
 assert(apply("00\n")==-EINVAL && apply("1x")==-EINVAL);
 access_ok=0;assert(apply("7")==-EPERM);access_ok=1;
 ready=0;assert(apply("1")==-EAGAIN);ready=1;
 qphase=3;assert(apply("7")==-EAGAIN);qphase=2;
 qerr=-1;assert(apply("7")==-EAGAIN);qerr=0;
 assert(!writes && !locked);
 for(unsigned int n=0;n<8;n++){
  char buf[]={'0'+n,'\n'};
  assert(q33_write(NULL,buf,2,NULL)==2 && q33_profile==n);
  assert(mock_tcp==(0xabcd0000u|(n%2?20u:5u)));
  assert(mock_udp==(0xba980000u|(n%2?10u:5u)));
 }
 qphase=4;writes=0;fault=1;
 assert(apply("0")==-EIO && q33_profile==7 && writes==4);
 assert(mock_tcp==0xabcd0014 && mock_udp==0xba98000a);
 fault=0;assert(apply("0")==1 && !q33_profile && !locked);
 mock_tcp=0;assert(apply("1")==-EIO);
 mock_udp=~0U;mock_tcp=5;assert(apply("1")==-EIO && !locked);
}
"""
with tempfile.TemporaryDirectory() as tmp:
 exe=str(Path(tmp)/'test-profile')
 subprocess.run(['gcc','-Wall','-Werror','-O2','-x','c','-','-o',exe],input=code,text=True,check=True)
 subprocess.run([exe],check=True)
print('Lab56 profile masks, readiness, access checks, 8 profiles and rollback passed (simulated MMIO)')
