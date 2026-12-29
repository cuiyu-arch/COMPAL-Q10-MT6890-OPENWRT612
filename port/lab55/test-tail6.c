/* Synthetic EDMA descriptors, real binding records and tail classifiers. */
#include "test-foe.h"
#include "ppe/ipv6-tail.inc"

/* Inject the state observed between q27_sync and q28_admit. */
static bool retry6(struct q28_event *rx, struct foe_entry *foe, u8 *data,
                   u32 state, bool dying, u32 cookie)
{
 struct test_ct {struct {struct {u32 state;} tcp;} proto;} obj={.proto.tcp.state=state}, *ct=&obj;
 struct packet {u8 *data;} packet={data}, *skb=&packet;
 bool ok=false,v6=true,normal=true;
 #define nf_ct_is_dying(c) (dying)
 #define nf_ct_get_id(c) (cookie)
 #include "race6.h"
 #undef nf_ct_get_id
 #undef nf_ct_is_dying
 return ok;
}

static void scenario(u32 path, u32 channel, u32 state)
{
 const u32 k=29496;
 struct foe_entry *foe=&table[k];
 struct q28_recent *slot=&q28_slots[k];
 struct q28_event e={.key=k,.reason=22,.sp=10,.state=BIND,.len=98,.path=path,
                     .v6=true,.family=6,.tcp=TCP_CONNTRACK_ESTABLISHED};
 u8 b[98]={2,0,0,0,0,2};
 u32 addr[8];
 b[12]=0x86;b[13]=0xdd;b[14]=0x60;b[19]=44;b[20]=6;
 b[22]=0x20;b[38]=0x20;b[53]=5;b[54]=1;b[55]=187;b[56]=0x30;b[57]=0x39;
 b[66]=0x50;b[67]=0x18;
 memcpy(addr,b+22,32);
 q30_bind(k,70,path,channel);
 q32_track(k,70,12345,443,false,true);
 q29_keys[k]=70;
 foe->ipv6_5t_route=(struct _ipv6_5t_route){.bfib1={BIND,0,IPV6_5T_ROUTE},
  .act_dp=1,.rxif_idx=40+channel,.ipv6_sip0=0x20000000,.ipv6_dip0=0x20000000,
  .ipv6_dip3=5,.sport=443,.dport=12345};
 q52_track_path(k,b);
 e.observed_serial=slot->serial;
 assert(!q53_isolate6(&e,foe,b,false,0));
 assert(q28_admit(slot,&e,70,jiffies,true,true));
 unsigned long deadline=slot->expires;
 e.serial=0;
 assert(!retry6(&e,foe,b,state,true,71) && !e.soft);
 assert(!retry6(&e,foe,b,state,true,70) && e.soft && e.drop_code==Q53_RECENT6);
 assert(e.failure==7);
 q28_record(&e,false);
 e.soft=false;
 for(int i=0;i<36;i++){
  b[22+i]^=1;assert(!q53_isolate6(&e,foe,b,false,0));b[22+i]^=1;
 }
 int off[]={0,5,12,13,14,19,20,66,67};
 for(unsigned i=0;i<sizeof(off)/sizeof(off[0]);i++) {
  u8 val=b[off[i]];b[off[i]]=i==8?2:0;
  assert(!q53_isolate6(&e,foe,b,false,0));b[off[i]]=val;
 }
 e.len=73;assert(!q53_isolate6(&e,foe,b,false,0));e.len=98;
 e.path=4;assert(!q53_isolate6(&e,foe,b,false,0));e.path=path;
 q29_keys[k]++;assert(!q53_isolate6(&e,foe,b,false,0));q29_keys[k]--;
 foe->ipv6_5t_route.dport++;assert(!q53_isolate6(&e,foe,b,false,0));foe->ipv6_5t_route.dport--;
 for(int i=0;i<80;i++){
  e.state=i%2?INVALID:UNBIND;e.soft=false;
  assert(q53_isolate6(&e,foe,b,false,0) && e.drop_code==Q53_RETIRED6);
  q28_record(&e,false);
 }
 assert(slot->expires==deadline && !q28_pending(jiffies) && !q28_hard);
 e.soft=false;jiffies=deadline;assert(!q53_isolate6(&e,foe,b,false,0));
 e.state=BIND;e.tcp=TCP_CONNTRACK_ESTABLISHED;
 assert(q28_admit(slot,&e,70,jiffies,true,true));
 e.state=FIN;e.tcp=TCP_CONNTRACK_FIN_WAIT;
 assert(q28_admit(slot,&e,70,jiffies,true,true) && e.late);
 e.pure_ack=true;assert(q28_admit(slot,&e,70,jiffies,false,true));
 e.pure_ack=false;
 slot->budget=0;
 for(int i=0;i<20;i++){
  e.soft=false;assert(!q28_admit(slot,&e,70,jiffies,true,true) && e.soft);
  q28_record(&e,false);
 }
 e=(struct q28_event){.key=k,.observed_serial=slot->serial,.reason=22,.sp=10,
    .state=FIN,.len=98,.path=path,.flags=0x18,.v6=true,.family=6,.tcp=state};
 if(channel==3) {
  e.state=BIND;e.tcp=TCP_CONNTRACK_ESTABLISHED;
  assert(!retry6(&e,foe,b,0,false,70));
  assert(retry6(&e,foe,b,state,false,70) && e.tcp==state);
 }
 foe->ipv6_5t_route.bfib1.state=e.state;
 assert(!q28_admit(slot,&e,70,jiffies,true,true) && e.drop_code==Q35_CLOSED);
 q51_retire6(slot,&e,jiffies,addr,0x01bb3039,false);
 assert(e.soft);q28_record(&e,false);
 unsigned long until=slot->drain_until;
 jiffies=until-1;
 for(int i=0;i<512;i++){
  e.soft=false;
  assert(q53_isolate6(&e,foe,b,false,0) && e.drop_code==Q35_DRAIN);
  q28_record(&e,false);
 }
 e.state=INVALID;e.soft=false;
 assert(q53_isolate6(&e,foe,b,false,0) && e.drop_code==Q53_RETIRED6);
 q28_record(&e,false);
 e.soft=false;
 assert(slot->drain_until==until && !q28_pending(jiffies) && !q28_hard);
 jiffies=until;assert(!q53_isolate6(&e,foe,b,false,0));
 q30_bind(k,70,path,channel);q32_track(k,70,12345,443,false,true);
 e.state=BIND;e.tcp=TCP_CONNTRACK_ESTABLISHED;
 assert(!q28_admit(slot,&e,70,jiffies,true,true) && e.drop_code==Q30_IDENTITY);
 assert(!q53_isolate6(&e,foe,b,false,0));
 // Early live close. No prior established RX. No delivery from this record.
 q29_keys[k]=70;foe->ipv6_5t_route.bfib1.state=BIND;q52_track_path(k,b);
 e.tcp=state;e.flags=0x18;e.observed_serial=0;
 assert(!q28_admit(slot,&e,70,jiffies,true,true) && e.drop_code==Q30_IDENTITY);
 e.observed_serial=slot->serial;e.flags=0x02;
 assert(!q28_admit(slot,&e,70,jiffies,true,true) && e.drop_code==Q30_IDENTITY);
 e.flags=0x18;
 assert(!q28_admit(slot,&e,70,jiffies,true,true) && e.drop_code==Q35_CLOSED);
 q51_retire6(slot,&e,jiffies,addr,0x01bb3039,false);
 assert(e.early_close && e.soft && slot->drain_until==jiffies+HZ);
 e.soft=false;b[54]^=1;assert(!q53_isolate6(&e,foe,b,false,0));b[54]^=1;
 jiffies+=HZ-1;assert(q53_isolate6(&e,foe,b,false,0));e.soft=false;
 ++jiffies;assert(!q53_isolate6(&e,foe,b,false,0));
}
int main(void)
{
 q32_serial=195;
 for(int path=1;path<=3;path++)
  for(int channel=2;channel<=3;channel++)
   for(int state=6;state<=8;state++) scenario(path,channel,state);
 assert(!q28_hard && !q30_cooldowns && !q28_burst);
 assert(q51_closed6==18 && q51_drain6==9216 && q53_recent6==18);
 assert(q53_retired6==1458 && q53_budget6==360 && q53_race6==9);
 assert(q54_short6==18);
 assert(!qbind_lock && !q28_lock && !writes);
 puts("PASS Lab55 IPv6 18 paths/states, 9216 drain drops, expiry, reuse, FIN/ACK and tuple mismatch");
}
