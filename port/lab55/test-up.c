/* Host fixture. Production builder and observer, no DMA or live sockets. */
#include <arpa/inet.h>
#undef IPPROTO_TCP
#undef IPPROTO_UDP
#include "test-foe.h"
typedef uint16_t u16;
#define NFPROTO_IPV4 2
#define NFPROTO_IPV6 10
#define MDMA_PSE_PORT 10
#define IP_CT_DIR_ORIGINAL 0
#define IP_CT_DIR_REPLY 1
#define IPS_ASSURED 4
#define spin_lock_irqsave(p,f) do { (f)=0;spin_lock_bh(p); } while(0)
#define spin_unlock_irqrestore(p,f) do {assert(!(f));spin_unlock_bh(p);} while(0)
struct endpoint {union {u32 ip,ip6[4];} u3; struct {u16 all;} u;u8 l3num,protonum;};
struct nf_conntrack_tuple {struct endpoint src,dst;};
struct nf_conn {struct {struct nf_conntrack_tuple tuple;} tuplehash[2]; u32 status;struct {struct {int state;} tcp;} proto;};
struct tcphdr {u32 seq;bool ack,syn,fin,rst;};
struct sk_buff {u8 *data;u32 len,mark,headlen;bool gso,encapsulation;};
#define skb_is_gso(s) ((s)->gso)
#define skb_headlen(s) ((s)->headlen)
#define nf_ct_is_confirmed(c) (1)
static u32 q48_wan=2,q48_generation=41;
static bool paused;
#define qpaused() paused
#include "ppe/uplink.inc"
int main(void)
{
 for(int v=0;v<2;v++)for(u32 ch=2;ch<=3;ch++){
  struct nf_conn ct={.status=IPS_ASSURED,.proto.tcp.state=TCP_CONNTRACK_ESTABLISHED};
  struct nf_conntrack_tuple *o=&ct.tuplehash[0].tuple,*r=&ct.tuplehash[1].tuple;
  u8 ip[1280]={0},*tcp=ip+(v?40:20);
  struct tcphdr th={.ack=true,.seq=htonl(21)};
  struct sk_buff b={.data=ip,.len=1280,.headlen=60};
  u16 client=12345,translated=v?12345:23456;
  q48_wan=ch;
  ip[0]=v?0x60:0x45;ip[v?6:9]=6;
  if(v){ip[4]=4;ip[5]=216;ip[8]=0x24;ip[23]=7;ip[24]=0x20;ip[39]=8;}
  else{ip[2]=5;ip[12]=10;ip[15]=17;ip[16]=1;ip[19]=4;}
  tcp[0]=translated>>8;tcp[1]=translated;tcp[2]=1;tcp[3]=187;tcp[7]=21;tcp[12]=80;tcp[13]=24;
  o->src.l3num=r->src.l3num=v?NFPROTO_IPV6:NFPROTO_IPV4;
  o->dst.protonum=r->dst.protonum=6;
  o->src.u.all=htons(client);r->dst.u.all=htons(translated);o->dst.u.all=r->src.u.all=htons(443);
  memcpy(&r->dst.u3,ip+(v?8:12),v?16:4);
  memcpy(&o->dst.u3,ip+(v?24:16),v?16:4);
  r->src.u3=o->dst.u3;o->src.u3=r->dst.u3;
  if(!v)o->src.u3.ip=htonl(0xc0a84d64);
  u8 idx=q54_index(21,translated);
  struct q54_ticket *t=&q54_pending[idx];
  q54_reset(false);q54_offer(&ct,&th,&b,1280);assert(!t->channel);
  q54_reset(true);
  th.syn=true;q54_offer(&ct,&th,&b,1280);assert(!t->channel);th.syn=false;
  q54_offer(&ct,&th,&b,1280);
  assert(t->channel==ch && t->foe.ipv4_hnapt.bfib1.state==INVALID);
  struct _info_blk2 info=v?t->foe.ipv6_5t_route.iblk2:t->foe.ipv4_hnapt.iblk2;
  assert((info.dp|(info.dp1<<3))==10);
  assert((v?t->foe.ipv6_5t_route.minfo:t->foe.ipv4_hnapt.minfo)==(0x8000|(ch<<4)));
  if(!v)assert(t->foe.ipv4_hnapt.sip==0xc0a84d64 && t->foe.ipv4_hnapt.new_sport==23456);
  for(u8 *x=ip+(v?8:12);x<tcp+8;x++){
   *x^=1;q54_dpmaif(&b,ch,2,false);assert(t->channel);*x^=1;
  }
  q54_dpmaif(&b,5-ch,0,false);q54_dpmaif(&b,ch,4,false);
  q48_generation++;q54_dpmaif(&b,ch,0,false);q48_generation--;
  jiffies+=HZ;q54_dpmaif(&b,ch,0,false);assert(t->channel);
  q54_offer(&ct,&th,&b,1280);paused=true;q54_dpmaif(&b,ch,0,false);paused=false;
  assert(t->channel);q54_dpmaif(&b,ch,ch,true);assert(!t->channel);
  q54_dpmaif(&b,ch,ch,true);
  q54_reset(false);
 }
 assert(q54_plan==8 && q54_v4==2 && q54_v6==2 && q54_pressure==4);
 assert(q54_txq[2]==2 && q54_txq[3]==2 && !writes && !q54_lock);
 puts("PASS Lab55 UL IPv4 SNAT / IPv6 forward, MDMA queue and channel, pause, duplicate, reuse, expiry, no publication");
}
