"""Compile the shipped Lab55 decision and measurement code with packet fixtures."""
from pathlib import Path
import tempfile,subprocess
d=Path(__file__).resolve().parent/'ppe'
q=(d/'quic.inc').read_text()
a=(d/'arbitrate.inc').read_text()
s=(d/'syn.inc').read_text()
assert 'allow && skip && udp && t->dst.u.all == htons(443)' in a
assert 's->stage == Q29_WAIT && s->cookie == id && s->generation == q48_generation' in a
assert 'ct->status & IPS_ASSURED' in (d/'q10-edma.inc').read_text()
assert 'set_bit(' not in q and 'IPS_OFFLOAD' in q
c=r"""
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdbool.h>
#include <arpa/inet.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef long atomic64_t;
#define HZ 1000UL
#define jiffies_to_msecs(x) (x)
#define time_after_eq(a,b) ((long)((a)-(b))>=0)
#define atomic64_inc(p) (++*(p))
#define atomic64_add(n,p) (*(p)+=(n))
#define READ_ONCE(a) (a)
#define WRITE_ONCE(a,b) ((a)=(b))
#define IPS_SEEN_REPLY 1
#define IPS_CONFIRMED 2
#define IPS_ASSURED 4
#define IPS_DYING 8
#define IPS_FIXED_TIMEOUT 16
#define IPS_NAT_CLASH 32
#define IPS_OFFLOAD 64
#define IPS_SEQ_ADJUST 128
#define IPS_HELPER 256
#define IPS_DST_NAT 512
enum ip_conntrack_info {IP_CT_DIR_ORIGINAL,IP_CT_DIR_REPLY};
#define CTINFO2DIR(i) (i)
struct nf_conn {unsigned long status;struct {struct {unsigned long stream_ts;} udp;} proto;};
struct q29_slot {bool udp_grace,initial,advanced;};
struct sk_buff {unsigned int len;bool gso;struct nf_conn *ct;int dir;};
struct udphdr {uint16_t source,dest,len,check;};
static unsigned long jiffies;
static bool zone;
static struct udphdr udp;
static u8 fixture[27];
#define skb_is_gso(s) ((s)->gso)
#define nf_ct_zone_equal(a,b,c) zone
#define nf_ct_get(s,i) (*(i)=(s)->dir,(s)->ct)
#define skb_header_pointer(s,o,n,b) (&udp)
#define skb_copy_bits(s,o,p,n) (memcpy(p,fixture,n),0)
static u32 get_unaligned_be32(const u8 *p){u32 x;memcpy(&x,p,4);return ntohl(x);}
"""+q+s[s.index('struct q49_syn {'):s.index('static unsigned int q49_forward')].replace('static DEFINE_SPINLOCK(q49_syn_lock);','')+r"""
int main(void) {
 struct nf_conn ct={.status=3};struct q29_slot slot={.udp_grace=true};
 struct sk_buff skb={.ct=&ct,.len=1248,.dir=1};zone=true;
 ct.proto.udp.stream_ts=2000;jiffies=400;
 udp.source=htons(443);udp.len=htons(1208);udp.check=1;
 fixture[0]=0xc0;fixture[4]=1;
 assert(q49_initial_packet(&skb,40));
 assert(!q49_initial_packet(&skb,41) && !q49_initial_packet(&skb,2000));
 for(int i=0;i<256;i++) {
   fixture[5]=i;
   assert(q49_initial_header(fixture,1200)==(i<=20));
 }
 fixture[5]=20;fixture[26]=21;assert(!q49_initial_header(fixture,1200));fixture[26]=0;
 for(int i=0;i<256;i++){fixture[0]=i;assert(q49_initial_header(fixture,1200)==(i>=192 && i<208));}
 fixture[0]=0xd0;fixture[1]=0x6b;fixture[2]=0x33;fixture[3]=0x43;fixture[4]=0xcf;
 assert(q49_initial_header(fixture,1200));assert(!q49_initial_header(fixture,1199));
 udp.check=0;q49_quic(&slot,&ct,false,&skb,40);assert(!slot.initial);udp.check=1;
 skb.gso=true;q49_quic(&slot,&ct,false,&skb,40);assert(!slot.initial);skb.gso=false;
 zone=false;q49_quic(&slot,&ct,false,&skb,40);assert(!slot.initial);zone=true;
 for(int bit=4;bit<=512;bit*=2){
   ct.status=3|bit;q49_quic(&slot,&ct,false,&skb,40);assert(!slot.initial);
 }
 ct.status=3;skb.dir=0;q49_quic(&slot,&ct,true,&skb,40);assert(!slot.advanced);
 skb.dir=1;q49_quic(&slot,&ct,false,&skb,40);assert(slot.initial && !slot.advanced);
 q49_quic(&slot,&ct,true,&skb,40);assert(!slot.advanced);
 skb.dir=0;q49_quic(&slot,&ct,true,&skb,40);
 assert(ct.proto.udp.stream_ts==400 && ct.status==3 && slot.advanced);
 jiffies=600;q49_quic(&slot,&ct,true,&skb,40);
 assert(q49_advance==1 && q49_initial==1 && ct.proto.udp.stream_ts==400);
 slot=(struct q29_slot){.udp_grace=true,.initial=true};
 q49_quic(&slot,&ct,true,&skb,40);assert(!slot.advanced);
 struct q49_syn pair={0};
 q49_pair(&pair,1,true,0);assert(!q49_matched);
 q49_pair(&pair,1,false,50);q49_pair(&pair,2,false,60);q49_pair(&pair,2,true,70);
 q49_pair(&pair,1,false,1050);q49_pair(&pair,1,true,1250);q49_pair(&pair,1,true,1290);
 assert(q49_matched==1 && q49_ms==1200 && q49_collision==1 && q49_slow_retry==1);
 q49_pair(&pair,8,false,1300);q49_pair(&pair,8,true,31300);assert(q49_matched==1);
 q49_pair(&pair,9,false,~0UL-9);q49_pair(&pair,9,true,10);
 assert(q49_matched==2 && q49_ms==1220 && q49_slow==1 && q49_repeats==1);
}
"""
with tempfile.TemporaryDirectory() as t:
 exe=Path(t)/'fastpath'
 subprocess.run(['cc','-xc','-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all','-no-pie','-o',exe,'-'],input=c,text=True,check=True)
 subprocess.run([exe],check=True)
print('PASS Lab55 QUIC v1/v2, CT policy, one-shot deadline, SYN retry/collision/wrap')
