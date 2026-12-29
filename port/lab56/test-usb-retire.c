#include "test-foe.h"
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
 /* A station leaves with IPv4 FIN and IPv6 BIND still published. */
 u8 wifi[78]={2,0,0,0,0,8}, other[6]={2,0,0,0,0,9};
 wifi[12]=8;wifi[14]=0x45;wifi[23]=6;wifi[29]=1;wifi[33]=2;wifi[35]=3;wifi[37]=4;
 for(u32 n=10;n<15;n++){
  q28_slots[n]=(struct q28_recent){.owner=true,.path=n==14?1:2,.key=n,.cookie=n+1,.serial=n+2};
  q29_keys[n]=n+1;
  table[n]=table[k];table[n].ipv4_hnapt.bfib1.state=FIN;
  if(n==11){
   q28_slots[n].v6=true;
   table[n]=table[j];table[n].ipv6_5t_route.bfib1.state=BIND;
  }
  q52_track_path(n,n==12?other:wifi);
 }
 table[13].ipv4_hnapt.dport++;
 struct foe_entry snap=table[10];
 rx=(struct q28_event){.key=10,.observed_serial=12,.reason=22,.sp=10,.len=78,.state=FIN};
 assert(!q52_retired_rx(&rx,&snap,wifi));
 q10_wifi_station(wifi,false);
 assert(q55_left==1 && q55_retired==2 && q55_skip==1 && q55_offline(wifi));
 assert(q29_keys[12] && q29_keys[13] && q29_keys[14] && !q55_offline(other));
 assert(q52_retired_rx(&rx,&snap,wifi) && rx.drop_code==Q55_WIFI_GONE);
 q28_record(&rx,false);assert(q55_wifi_late==1 && !q28_hard);
 rx.state=INVALID;
 assert(q52_retired_rx(&rx,&table[10],wifi));
 rx.observed_serial++;assert(!q52_retired_rx(&rx,&table[10],wifi));rx.observed_serial--;
 wifi[5]++;assert(!q52_retired_rx(&rx,&table[10],wifi));wifi[5]--;
 wifi[37]++;assert(!q52_retired_rx(&rx,&table[10],wifi));wifi[37]--;
 rx.key=11;rx.observed_serial=13;rx.len=64;
 memcpy(pkt,wifi,6);
 assert(q52_retired_rx(&rx,&table[11],pkt));
 q10_wifi_station(wifi,true);assert(!q55_offline(wifi));
 jiffies+=2*HZ;
 assert(!q52_retired_rx(&rx,&table[11],pkt));
 puts("PASS WiFi departure: IPv4 FIN, IPv6, serial, MAC, ports, NAT reuse, other clients, USB, expiry and rejoin");
 puts("PASS Lab56 USB 2544/30348, reuse, NAT, path, carrier, cache, IPv6, expiry");
}
