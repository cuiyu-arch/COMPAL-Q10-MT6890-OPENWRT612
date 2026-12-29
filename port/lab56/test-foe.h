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
enum { INVALID, UNBIND, BIND, FIN, IPV4_HNAPT, IPV6_5T_ROUTE };
struct info {u32 state,udp,pkt_type;};
struct _info_blk2 {u32 dp,dp1;};
struct _ipv4_hnapt {
 union {struct info bfib1,udib1;};
 u32 act_dp,rxif_idx,sip,dip,sport,dport,new_sip,new_dip,new_sport,new_dport,minfo;
 struct _info_blk2 iblk2;
};
struct _ipv6_5t_route {
 struct info bfib1;
 u32 act_dp,rxif_idx,ipv6_sip0,ipv6_sip1,ipv6_sip2,ipv6_sip3;
 u32 ipv6_dip0,ipv6_dip1,ipv6_dip2,ipv6_dip3,sport,dport,minfo;
 struct _info_blk2 iblk2;
};
struct foe_entry {union {struct _ipv4_hnapt ipv4_hnapt;struct _ipv6_5t_route ipv6_5t_route;};};
static struct foe_entry table[FOE_4TB_SIZ], *ppe1_foe_base=table;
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
#define Q19_MODEM_BASE 40
#define WRITE_ONCE(x,v) ((x)=(v))
#define DEFINE_SPINLOCK(lock) int lock
#define msecs_to_jiffies(x) (x)
typedef uint64_t u64;
enum { TCP_CONNTRACK_ESTABLISHED=3, TCP_CONNTRACK_FIN_WAIT, TCP_CONNTRACK_CLOSE_WAIT,
       TCP_CONNTRACK_LAST_ACK, TCP_CONNTRACK_TIME_WAIT, TCP_CONNTRACK_CLOSE };
#include "ppe/tail.inc"
#define EXPORT_SYMBOL(x)
#define is_valid_ether_addr(m) (!((m)[0]&1) && memcmp(m,"\0\0\0\0\0\0",6))
#include "ppe/usb.inc"


