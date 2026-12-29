/* Compile the actual retirement code with RAM-backed FOE and MMIO stubs.
 * This checks the policy only. No claim of reproducing DMA ordering. */
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef long atomic64_t;
#define FOE_4TB_SIZ 32768
#define ETH_ALEN 6
#define ETH_HLEN 14
#define ETH_P_IPV6 0x86dd
#define ETH_P_IP 0x800
#define IPPROTO_UDP 17
#define IPPROTO_TCP 6
#define HZ 1000
#define HIT_BIND_FORCE_TO_CPU 22
enum { INVALID, UNBIND, BIND, FIN, IPV4_HNAPT, IPV6_5T_ROUTE, Q51_USB_GONE, Q52_HANDOFF };
struct info {u32 state,udp,pkt_type;};
struct _ipv4_hnapt {
 union {struct info bfib1,udib1;};
 u32 act_dp,rxif_idx,sip,dip,sport,dport,new_sip,new_dip,new_sport,new_dport;
};
struct _ipv6_5t_route {
 struct info bfib1;
 u32 act_dp,rxif_idx,ipv6_sip0,ipv6_sip1,ipv6_sip2,ipv6_sip3;
 u32 ipv6_dip0,ipv6_dip1,ipv6_dip2,ipv6_dip3,sport,dport;
};
struct foe_entry {union {struct _ipv4_hnapt ipv4_hnapt;struct _ipv6_5t_route ipv6_5t_route;};};
static struct foe_entry table[FOE_4TB_SIZ], *ppe1_foe_base=table;
static struct q28_recent {u32 serial,key,cookie,path;bool owner,v6,udp;} q28_slots[FOE_4TB_SIZ];
struct q28_event {u32 key,reason,sp,len,state,drop_code;bool soft;};
static u32 q29_keys[FOE_4TB_SIZ], qbind_lock, reg=5, writes;
static bool qactive=true;
static unsigned long jiffies=22;
static struct net_device {bool online;} usb={true};
#define DECLARE_BITMAP(name,n) bool name[n]
#define __set_bit(k,b) ((b)[k]=true)
#define __clear_bit(k,b) ((b)[k]=false)
#define test_bit(k,b) ((b)[k])
#define for_each_set_bit(k,b,n) for(k=0;k<(n);k++) if ((b)[k])
#define BIT(n) (1U<<(n))
#define READ_ONCE(x) (x)
#define atomic64_inc(x) (++*(x))
#define time_before(a,b) ((long)((a)-(b))<0)
#define spin_lock_bh(x) assert(++*(x)==1)
#define spin_unlock_bh(x) assert(--*(x)==0)
#define dma_wmb() ((void)0)
#define readl(x) readctl()
static u32 readctl(void){return reg;}
#define writel(v,x) do {reg=(v);writes++;} while(0)
#define q10_med_ready() true
#define ether_addr_copy(a,b) memcpy(a,b,6)
#define ether_addr_equal(a,b) (memcmp(a,b,6)==0)
#define dev_get_by_name_rcu(n,s) (&usb)
#define netif_carrier_ok(d) ((d)->online)
#define netif_running(d) true
#define rcu_read_lock() ((void)0)
#define rcu_read_unlock() ((void)0)
static u32 get_unaligned_be16(const u8 *p){return p[0]*256U+p[1];}
static u32 get_unaligned_be32(const u8 *p){return get_unaligned_be16(p)*65536U+get_unaligned_be16(p+2);}
#include "ppe/usb.inc"

int main(void)
{
 u8 pkt[64]={2,0,0,0,0,2};
 const u32 k=2544, j=30348;
 struct q28_event rx={.key=k,.reason=22,.sp=10,.state=BIND,.len=64};
 pkt[12]=8;pkt[14]=0x45;pkt[23]=6;pkt[29]=1;pkt[33]=2;pkt[35]=3;pkt[37]=4;
 for(u32 i=0;i<5;i++){
  u32 n=i==0?k:i==1?j:i;
  q28_slots[n]=(struct q28_recent){.owner=true,.path=1,.key=n,.cookie=n+1,.serial=n+2};
  q29_keys[n]=n+1;
  table[n].ipv4_hnapt=(struct _ipv4_hnapt){.bfib1={BIND,0,IPV4_HNAPT},.act_dp=1,.rxif_idx=42,
    .sip=1,.new_sip=1,.new_dip=2,.sport=3,.new_sport=3,.new_dport=4,.dip=9,.dport=8};
  if(n==j){
   q28_slots[n].v6=true;
   table[j].ipv6_5t_route=(struct _ipv6_5t_route){.bfib1={FIN,0,IPV6_5T_ROUTE},.act_dp=1,
    .rxif_idx=42,.ipv6_sip0=0x20000000,.ipv6_dip3=5,.sport=6,.dport=7};
  }
  q52_track_path(n,pkt);
 }
 assert(!q52_retired_rx(&rx,&table[k],pkt));
 usb.online=false;
 assert(q52_retired_rx(&rx,&table[k],pkt) && rx.soft);
 table[2].ipv4_hnapt.dport++; /* Same index, different NAT mapping. */
 q28_slots[3].serial++;
 q28_slots[4].path=2;
 q52_track_path(4,pkt);
 q52_retire_paths(false);
 assert(q51_retired==2 && q51_changed==2 && reg==5 && writes==2);
 assert(!q29_keys[k] && !q29_keys[j]);
 assert(table[k].ipv4_hnapt.bfib1.state==INVALID && table[j].ipv6_5t_route.bfib1.state==INVALID);
 for(int i=2;i<=4;i++)assert(table[i].ipv4_hnapt.bfib1.state==BIND && q29_keys[i]);
 q52_retire_paths(false);assert(writes==2 && q51_retired==2);
 rx.state=INVALID;rx.soft=false;
 assert(q52_retired_rx(&rx,&table[k],pkt) && rx.soft && rx.drop_code==Q51_USB_GONE);
 for(int i=0;i<3;i++){
  int pos=i==0?5:i==1?29:37;
  pkt[pos]++;assert(!q52_retired_rx(&rx,&table[k],pkt));pkt[pos]--;
 }
 q52_retire_paths(true);
 assert(q52_freed==1 && writes==4 && !q29_keys[4]);
 rx.key=4;assert(q52_retired_rx(&rx,&table[4],pkt) && rx.drop_code==Q52_HANDOFF);
 q28_slots[4].serial++;assert(!q52_retired_rx(&rx,&table[4],pkt));
 q52_retire_paths(true);assert(writes==4);
 rx.key=j; pkt[12]=0x86;pkt[13]=0xdd;memset(pkt+14,0,50);
 pkt[14]=0x60;pkt[20]=6;pkt[22]=0x20;pkt[53]=5;pkt[55]=6;pkt[57]=7;
 assert(q52_retired_rx(&rx,&table[j],pkt));
 pkt[53]++;assert(!q52_retired_rx(&rx,&table[j],pkt));pkt[53]--;
 jiffies+=2*HZ;
 assert(!q52_retired_rx(&rx,&table[j],pkt));
 puts("PASS Lab52 USB 2544/30348, reuse, NAT, path, carrier, cache, IPv6, expiry");
}
