/* Two epochs per second. Decimal kbit/s and monotonic milliseconds. */
#pragma once
#include <stdint.h>
#include <stdlib.h>
enum { DOWN, UP, DIRS };
enum { LEARN, IDLE, HOLD, LOWER, RAISE, MISSING, FALLBACK, ERROR,
       RESTORE, RELIEF, EMERGENCY, PROTECTED, ALIGN, BISECT, LIMIT, QUEUE_GUARD, RELAX, SWITCH, WIFI_HOLD, WIFI_EASE, MIX_PROBE, VERIFY_DELAY, DL_PROBE, MIX_HOLD };
enum { TARGET=25, PEERS=3 };
static const int fallback[] = {1000000,300000};
static const int floor_rate[] = {4000,1000};
/* Matches the seven u64s in CAKE's optional private netlink attribute. */
struct mix_stat { uint64_t incoming,payload,ack_bytes,acks,memdrops,wire_drops,wire_limit; };
struct burst_stat { uint64_t memdrops,wire_drops,wire_limit,used,peak; };
struct wifi_stat { uint64_t bytes; unsigned packets,over,qlen,backlog,drops; int ifindex; };
struct link_stat {
    uint64_t bytes; unsigned drops,backlog,packets; int rate; uint64_t mobile; int valid;
    struct burst_stat burst; int has_burst;
    struct mix_stat mix; struct wifi_stat wifi; int has_mix; uint32_t memory,queued_bytes;
};
struct lane {
    int speed,avg_size,good,wait,action,desired;
    int clean,learned,age,score,pressure,prior,cooldown,queued,bulk,load;
    int ttl,bad,quiet,uncapped,since,high,guard,admitted,peak,peak_age,transition;
};
struct control {
    struct lane lane[DIRS];
    int base[PEERS],samples[PEERS],rtt,baseline,extra,votes,missing,high,idle;
    int last_dir,cap[DIRS],source,cell_rx,rebind;
    int incoming,payload,acks,ack_rate,memdrops,wire_drops,duplex,headroom,keep,drain,delay;
    int wifi_tx,wifi_over,wifi_busy,wifi_service,wifi_wait,wifi_hot,wifi_prev;
    int down_memdrops,down_wire_drops,wifi_delay,wifi_drops,wifi_fading;
    int down_delay,deep[DIRS],settle;
    int mix_service,mix_wait,mix_count,mix_slow,ap_epochs,ap_rate;
    int mix_peak[DIRS];
    int ul_loss,ul_good,ul_probe_wait,ul_demand,ul_slow;
};
static int smaller(int x,int y) { return x<y ? x : y; }
static int larger(int x,int y) { return x>y ? x : y; }

/* Per-path propagation time. With only two paths require agreement to cut.
 * An idle baseline may rise slowly after a radio or route change. */
static void latency(struct control *c,const int ms[],int quiet)
{
    int ids[PEERS],n=0;
    c->rtt=c->baseline=c->extra=-1;
    for(int i=0;i<PEERS;i++) {
        if(ms[i]<1 || ms[i]>3000) continue;
        if(!c->base[i] || ms[i]<c->base[i]) c->base[i]=ms[i];
        else if(quiet && c->idle>12 && ms[i]>c->base[i]+2)
            c->base[i]+=smaller(4,larger(1,(ms[i]-c->base[i])/8));
        if(c->samples[i]<3) c->samples[i]++;
        if(c->samples[i]<3) continue;
        int j=n++;
        while(j>0 && ms[ids[j-1]]-c->base[ids[j-1]] > ms[i]-c->base[i]) {
            ids[j]=ids[j-1]; j--;
        }
        ids[j]=i;
    }
    c->votes=n;
    if(n<2) return;
    int winner=ids[(n-1)/2];
    c->rtt=ms[winner];
    c->baseline=c->base[winner];
    c->extra=c->rtt-c->baseline;
}

/* AMBR is an upper bound. The ramp starts at a fraction of it. */
static int start_rate(int i,int cap)
{
    int seed=i==DOWN ? smaller(200000,larger(128000,cap/5)) :
                       smaller(80000,larger(14000,cap*27/100));
    return smaller(cap,seed);
}
static int window_bytes(int i,int rate)
{
    /* skb truesize on the AP is unrelated to the amount of useful
     * data waiting on the radio. This is a ceiling, not a reservation.
     * Exceeding Lab79's legacy credit enables the independent 32 ms
     * wire guard in 7401: from the first packet, including pure uploads. */
    if(i==UP) return smaller(8<<20,larger(2<<20,rate*32));
    /* At normal rates allow 4.8 times the 40 ms LAN byte ceiling for
     * skb accounting. Both limits follow live rate changes. */
    return smaller(12<<20,larger(2<<20,rate*24));
}
/* Raise a ceiling, never reserve pages. Only UP can borrow additional ACK headroom. */
static int memory_budget(const struct control *c,int i,int rate)
{
    int bytes=window_bytes(i,rate);
    if(i==UP) bytes=larger(bytes,c->headroom);
    return bytes;
}
static int kbps(uint64_t bytes,int elapsed)
{
    if(elapsed<=0 || bytes>(uint64_t)elapsed*20000000/8) return -1;
    return (int)(bytes*8/elapsed);
}
/* Qdisc backlog is reported in bytes as well as packets. A few dozen
 * packets are not equally costly on a 10 and a 200 Mbit/s bearer. */
static int queue_ms(const struct link_stat *n)
{
    if(n->rate<=0) return 0;
    uint64_t ms=(uint64_t)n->queued_bytes*8/n->rate;
    return ms>INT32_MAX ? INT32_MAX : (int)ms;
}
static void measure_mix(struct control *c,const struct link_stat now[],
                        const struct link_stat old[],int elapsed)
{
    const struct mix_stat *m=&now[UP].mix,*last=&old[UP].mix;
    const struct wifi_stat *w=&now[DOWN].wifi,*prev=&old[DOWN].wifi;
    int down=c->lane[DOWN].speed;
    c->incoming=c->payload=c->ack_rate=c->acks=c->memdrops=c->wire_drops=-1;
    if(now[UP].has_mix && old[UP].has_mix && m->incoming>=last->incoming &&
       m->payload>=last->payload && m->ack_bytes>=last->ack_bytes &&
       m->acks>=last->acks && m->memdrops>=last->memdrops &&
       m->acks-last->acks<=INT32_MAX && m->memdrops-last->memdrops<=INT32_MAX &&
       m->wire_drops>=last->wire_drops && m->wire_drops-last->wire_drops<=INT32_MAX) {
        c->incoming=kbps(m->incoming-last->incoming,elapsed);
        c->payload=kbps(m->payload-last->payload,elapsed);
        c->ack_rate=kbps(m->ack_bytes-last->ack_bytes,elapsed);
        c->acks=(int)(m->acks-last->acks);
        c->memdrops=(int)(m->memdrops-last->memdrops);
        c->wire_drops=(int)(m->wire_drops-last->wire_drops);
    }
    /* Only sustained data can trigger radio relief. Bridge short gaps
     * between TCP loss and retransmission, never infer uploads from ACKs. */
    if(c->payload<0 || down<12000) c->duplex=0;
    else if(c->payload>=512) c->duplex=3;
    else if(c->duplex) c->duplex--;
    /* skb truesize can exceed the wire bytes many times over. Revoke
     * the burst allowance for sustained wire backlog or severe RTT. */
    c->down_delay=queue_ms(&now[DOWN]);
    c->delay=queue_ms(&now[UP]);
    c->drain=c->delay>=25 ? smaller(3,c->drain+1) : 0;
    if(c->drain>=2 || c->extra>=85 || c->memdrops<0) {
        c->headroom=c->keep=0;
    } else if((c->payload>=512 || c->duplex || c->acks>=8) &&
              c->memdrops>0 && !c->drain && c->wire_drops==0) {
        /* Double on real skb pressure, never for a wire-limit drop. */
        int base=window_bytes(UP,now[UP].rate);
        int actual=smaller(8<<20,(int)now[UP].memory);
        if(!actual) actual=larger(base,c->headroom);
        c->headroom=smaller(8<<20,larger(base,actual*2));
        c->keep=10;
    } else if(c->headroom) {
        if(c->duplex || c->payload>=512) c->keep=10;
        else if(c->keep && !--c->keep) c->headroom=0;
    }

    const struct burst_stat *b=&now[DOWN].burst,*p=&old[DOWN].burst;
    c->down_memdrops=c->down_wire_drops=-1;
    if(now[DOWN].has_burst && old[DOWN].has_burst &&
       b->memdrops>=p->memdrops && b->memdrops-p->memdrops<=INT32_MAX &&
       b->wire_drops>=p->wire_drops && b->wire_drops-p->wire_drops<=INT32_MAX) {
        c->down_memdrops=b->memdrops-p->memdrops;
        c->down_wire_drops=b->wire_drops-p->wire_drops;
    }
    int previous_delay=c->wifi_delay;
    c->wifi_fading=0;
    c->wifi_tx=c->wifi_over=c->wifi_delay=c->wifi_drops=-1;
    c->wifi_hot=0;
    if(c->wifi_wait) c->wifi_wait--;
    if(w->ifindex>0 && w->ifindex==prev->ifindex && w->bytes>=prev->bytes &&
       w->packets>=prev->packets && w->over>=prev->over &&
       w->over-prev->over<=INT32_MAX) {
        c->wifi_tx=kbps(w->bytes-prev->bytes,elapsed);
        c->wifi_over=(int)(w->over-prev->over);
        if(w->drops>=prev->drops && w->drops-prev->drops<=INT32_MAX)
            c->wifi_drops=w->drops-prev->drops;
        if(c->wifi_tx>0) {
            uint64_t ms=(uint64_t)w->backlog*8/c->wifi_tx;
            c->wifi_delay=ms>INT32_MAX ? INT32_MAX : (int)ms;
        }
    }
    /* Only attribute congestion to this AP if most of the downstream
     * traffic is going through it. Ignore single spikes and counter resets. */
    if(!c->duplex || c->wifi_tx<down/2 || c->wifi_tx>down*5/4) {
        c->wifi_service=c->wifi_busy=c->wifi_wait=c->wifi_prev=0;
        return;
    }
    unsigned sent=w->packets-prev->packets;
    int overflow=c->wifi_over>=12 && (int64_t)c->wifi_over*50>=sent;
    int deep=(w->qlen>=288 && prev->qlen>=288) ||
             (c->wifi_delay>=18 && previous_delay>=18);
    /* An overlimit delta can cover an already drained burst. Do not
     * interpret the following TCP slowdown as sustainable AP capacity. */
    c->wifi_fading=overflow && !deep && c->wifi_prev>0 &&
        c->wifi_tx<c->wifi_prev*60/100 && w->qlen<48 &&
        c->wifi_delay>=0 && c->wifi_delay<6;
    int flat=!c->wifi_prev || c->wifi_tx<=c->wifi_prev*105/100;
    c->wifi_hot=overflow || deep;
    c->wifi_busy=c->wifi_hot ? smaller(30,c->wifi_busy+1) : 0;
    c->wifi_service=c->wifi_service ? (3*c->wifi_service+c->wifi_tx)/4 : c->wifi_tx;
    c->wifi_prev=c->wifi_tx;
    if(!flat && c->wifi_busy>1) c->wifi_busy=1;
}
static int traffic(struct control *c,const struct link_stat now[],
                   const struct link_stat old[],int elapsed)
{
    int busy=0;
    c->cell_rx=-1;
    if(now[DOWN].valid && old[DOWN].valid && now[DOWN].mobile>=old[DOWN].mobile)
        c->cell_rx=kbps(now[DOWN].mobile-old[DOWN].mobile,elapsed);
    for(int i=0;i<DIRS;i++) {
        struct lane *l=&c->lane[i];
        uint64_t bytes=now[i].bytes-old[i].bytes;
        unsigned count=now[i].packets-old[i].packets;
        l->prior=l->speed;
        l->speed=larger(0,kbps(bytes,elapsed));
        l->avg_size=count && bytes/count<INT32_MAX ? (int)(bytes/count) : 0;
        l->desired=now[i].rate;
        if(l->speed>=(i==DOWN ? 600 : 200) || now[i].backlog) busy=1;
    }
    measure_mix(c,now,old,elapsed);
    c->idle=busy ? 0 : smaller(c->idle+1,1000000);
    return busy;
}

static void evidence(struct control *c,int i,const struct link_stat n[],
                     const struct link_stat old[],int fresh)
{
    struct lane *l=&c->lane[i];
    int r=n[i].rate,other=c->lane[1-i].speed;
    int loss=n[i].drops>old[i].drops;
    int small=l->avg_size>0 && l->avg_size<256 && (int64_t)l->speed*3<other;
    int upload=i==UP && c->duplex && c->payload>=512;
    if(upload) small=0;
    if(i==UP) {
        if(c->ul_probe_wait) c->ul_probe_wait--;
        int data=c->payload>=1500 && c->incoming>0 &&
            (int64_t)c->payload*2>=c->incoming;
        c->ul_demand=data ? smaller(16,c->ul_demand+1) : 0;
        c->ul_loss=!data ? 0 : loss ? 4 : larger(0,c->ul_loss-1);
        if(data) small=0;
    }
    if(i==UP && c->payload==0 && c->incoming>0 &&
       c->ack_rate>=c->incoming*95/100 && c->acks>0) small=1;
    l->queued=loss || n[i].backlog>2;
    int persistent=(i==DOWN ? c->down_delay : c->delay)>=18 || n[i].backlog>=512;
    c->deep[i]=fresh && persistent ? smaller(3,c->deep[i]+1) : 0;
    /* WAN RX includes PPE. Use it only as corroborating demand, never
     * sum it with LAN throughput or treat it as delivered goodput. */
    int arrival=i==DOWN && c->cell_rx>0 ? c->cell_rx : 0;
    if(upload && c->incoming>0) arrival=c->incoming;
    l->admitted=larger(l->speed,smaller(arrival,r));
    int use=smaller(100,(int)((int64_t)l->admitted*100/r));
    int deep=n[i].backlog>=16 || (loss && l->queued && n[i].backlog>1);
    l->guard=l->queued || (i==DOWN && arrival>r*85/100);
    l->bulk=!small && (upload || l->speed>=(i==DOWN?8000:1500) || (use>=64 && l->speed>=100)
                           || (deep && l->speed>=(i==DOWN?600:150)));
    l->pressure=l->bulk && (use>=82 || deep || (l->queued && use>=55));
    /* The mean of departures may be 77 bytes even with data queued.
     * Only chase the uplink ceiling when arrivals really approach it. */
    if(upload && use<70) l->pressure=0;
    l->score=l->bulk ? 1+use+15*l->queued+10*l->pressure : 0;
    l->load=use;
    l->since=l->bulk ? smaller(l->since+1,10000) : 0;
    l->quiet=(!l->queued && (small || (use<=32 && l->speed<=(i==DOWN?24000:4000))))
              ? smaller(l->quiet+1,10000) : 0;
    if(l->ttl && !--l->ttl) l->bad=0;
    if(l->age && !--l->age) l->learned=0;
    if(l->peak_age && !--l->peak_age) l->peak=0;
    if(l->wait) l->wait--;
    if(l->cooldown) l->cooldown--;
    if(upload && (use<70 || l->speed<r*65/100)) {l->clean=0;return;}
    if(fresh && l->bulk && !l->quiet && c->extra<=35 && l->speed>=l->peak) {
        l->peak=smaller(r,l->speed);
        l->peak_age=120;
    }
    if(!fresh || !l->bulk || l->quiet || c->extra>20) {l->clean=0;return;}
    int delivered=smaller(r,l->speed);
    if(l->clean && smaller(l->clean,delivered)>=l->learned) {
        l->learned=smaller(l->clean,delivered);
        l->age=180;
    }
    l->clean=delivered;
}

/* Only align a non-binding shaper on repeated congestion, stable
 * transfers and no local congestion. Do not learn from our own drops. */
static int cut(struct control *c,int i,int r,int mild)
{
    struct lane *l=&c->lane[i];
    int severe=c->extra>=85,alarm=c->extra>=150 && l->high>=3;
    int floor=smaller(c->cap[i],floor_rate[i]);
    int observed=larger(l->speed,l->prior);
    int next=r*(alarm ? 88 : severe ? 94 : 98)/100;
    l->action=alarm ? EMERGENCY : severe ? RELIEF : LOWER;
    if(l->guard && i==DOWN && !alarm && l->load>=85 && l->speed<r*68/100) {
        /* Strong inflow and low output: let CAKE drain first. */
        if(!severe && l->high<6) { l->action=QUEUE_GUARD;return r; }
        next=r*(severe ? 96 : 99)/100;
        l->action=QUEUE_GUARD;
    } else if(!l->guard && !l->pressure && observed<r*80/100) {
        if(!l->prior || smaller(l->speed,l->prior)<observed/2 ||
           (!severe && l->high<4) || (i==DOWN && c->cell_rx<0 && !alarm)) {
            l->action=HOLD;
            return r;
        }
        /* The first RTT peak during TCP startup does not measure link
         * capacity. A low-load UL with payload uses bearer_guard instead. */
        if(i==DOWN) observed=larger(observed,c->cell_rx);
        next=smaller(next,larger(r/(alarm ? 3 : 2),observed*(severe ? 98 : 105)/100));
        l->action=ALIGN;
    }
    /* A confirmed small excursion should not realign an open shaper
     * with a temporary TCP trough. There is only one RTT signal: allow
     * the previous adjustment to settle before cutting either direction. */
    if(i==UP && c->ul_demand && c->extra<150 && next<r*94/100) {
        next=r*94/100;
        l->action=RELIEF;
    }
    if(mild) {
        next=larger(next,r*99/100);
        l->action=LOWER;
    }
    if(!severe && l->learned) next=larger(next,smaller(r,l->learned*95/100));
    next=larger(floor,next);
    if(next>=r) {l->action=PROTECTED;return r;}
    l->bad=r;
    l->ttl=severe ? 12 : 7;
    l->wait=alarm ? 1 : 2;
    l->cooldown=severe ? 4 : 2;
    c->last_dir=i;
    c->settle=4;
    if(alarm && next<l->learned) l->learned=0;
    return next;
}

static int rise(struct control *c,int i,int r)
{
    struct lane *l=&c->lane[i];
    int cap=c->cap[i],goal=r;
    if(r>=cap || l->cooldown) return r;
    /* Background video/input is compatible with spare capacity. Each
     * direction recovers independently and stops at a bounded reference. */
    int light=i==DOWN && l->quiet>=5 && c->extra<=14 &&
              !c->settle && !c->wifi_hot && !l->bad;
    if((l->quiet>=8 && c->extra<=18) || light) {
        int ref=larger(l->learned,l->peak);
        if(!ref) ref=start_rate(i,cap);
        else ref=larger(ref,smaller(start_rate(i,cap),ref*125/100));
        if(l->bad) ref=smaller(ref,l->bad);
        l->good=0;
        if(ref<=r) return r;
        l->action=RELAX;
        l->cooldown=3;
        goal=smaller(ref,r+r/(light ? 2 : 3)+1);
    } else if(i==DOWN && c->extra>=21 && c->extra<=42 &&
              l->pressure && l->load>=72 && l->since>=3 &&
              !c->settle && !c->deep[DOWN] && c->down_delay<12 &&
              !c->wifi_hot && !c->wifi_wait && (!c->duplex || c->delay<12)) {
        /* With spare latency budget, probe the downlink without
         * displacing an upload. Respect the last rejected rate. */
        if(++l->good<2) return r;
        l->good=0;
        goal=r+r/25;
        if(l->bad) goal=smaller(goal,l->bad);
        if(goal<=r) return r;
        l->action=DL_PROBE;
    } else if(l->pressure && c->extra<=20) {
        if(++l->good<2) return r;
        l->good=0;
        if(l->bad>r) {
            int fast=i==DOWN && l->load>=70 && c->down_delay<12 && !c->wifi_hot;
            if(i==UP && c->ul_demand>=2 && c->delay<10 && !c->wifi_hot) fast=1;
            goal=r+(l->bad-r)*(fast ? 3 : 2)/4;
            l->action=BISECT;
        } else if(l->learned>r) {
            goal=smaller(l->learned,r+r/3+1);
            l->action=RESTORE;
        } else {
            int rapid=c->extra<=9 && l->load>=90 && !l->bad && l->since>=3;
            int step=rapid ? (i==DOWN ? 28 : 16) : (c->extra<=13 ? 12 : 6);
            if(i==DOWN && !rapid && l->load>=75 && c->down_delay<12)
                step+=c->duplex && !c->wifi_hot && !c->wifi_wait && c->delay<12 ? 6 : 2;
            l->action=RAISE;
            goal=r+larger(1,r*step/100);
        }
    } else l->good=0;
    return smaller(cap,goal);
}
/* Downstream CAKE is before the Wi-Fi queue. When the AP is saturated
 * while uploading, drain at measured service, then let rise() probe again.
 * Do not override a stronger RTT cut or a bearer/cap change. */
static void wifi_relief(struct control *c,int rate,int fresh)
{
    struct lane *d=&c->lane[DOWN];
    if(!fresh || !c->duplex || d->action==LIMIT || c->wifi_tx<0) return;
    int drained=c->wifi_fading && c->wifi_busy==2 && c->extra<=35 &&
        c->down_delay<10 && c->rtt<300;
    if(c->wifi_busy>=2 && !c->wifi_wait && !drained) {
        int floor=smaller(c->cap[DOWN],floor_rate[DOWN]);
        int target=larger(c->wifi_service*98/100,d->speed*94/100);
        /* Close unused headroom quickly. Near the service rate step
         * down only 4 percent, no more than once per second. */
        int step=rate>target*120/100 ? 84 : 96;
        int next=larger(floor,larger(target,rate*step/100));
        if(next<d->desired && next<rate) {
            d->desired=next;
            d->action=WIFI_EASE;
            d->good=0;
            c->wifi_wait=2;
        }
    }
    if((c->wifi_hot || c->wifi_wait) && d->desired>=rate) {
        d->action=WIFI_HOLD;
        d->desired=rate;
        d->good=0;
    }
}
/* Do not require a TCP flow recovering from burst loss to fill 70%
 * of the current shaper for two consecutive epochs. Try a bounded
 * increase only with real payload and evidence of demand, then wait.
 * A single weak epoch or ACK-only traffic cannot drive the ramp. */
static void upload_probe(struct control *c,const struct link_stat n[],int fresh)
{
    struct lane *u=&c->lane[UP];
    int r=n[UP].rate,cap=c->cap[UP];
    int burst=c->duplex && c->ul_loss && !c->memdrops && !c->wire_drops &&
              u->load>=22 && c->payload>=10000 && c->ul_demand>=3;
    int recent=c->ul_loss && u->load>=32 && c->payload>=4000;
    int strong=u->load>=70 && c->payload>=4000;
    int growing=u->load>=55 && c->payload>=4000 && u->prior>=2000 &&
                u->speed>u->prior+u->prior/10;
    int clean=c->extra<=22 || ((strong || burst || growing) && c->extra<=65 &&
                               c->delay<10 && c->down_delay<12 && !c->deep[UP] &&
                               !c->deep[DOWN] && !c->wire_drops);
    int available=fresh && clean && c->ul_demand>=2 &&
        c->delay<15 && !c->drain && !c->wifi_hot && !c->wifi_wait &&
        !u->wait && !u->cooldown && !u->bad && !c->settle &&
        !c->ul_probe_wait && u->desired>=r && u->action!=LIMIT && r<cap;
    if(!available || c->rtt>=300 || (!strong && !recent && !growing && !burst)) {
        c->ul_good=0; return;
    }
    if(!strong && !growing && ++c->ul_good<2) return;
    c->ul_good=0;
    int step=strong ? (c->extra<=12 ? 40 : c->extra<=22 ? 30 : 16) :
             growing ? 22 : burst ? 18 : 14;
    int goal=smaller(cap,r+r*step/100);
    /* An AQM drop can push TCP below 1/3 of the open ceiling. Give
     * sustained payload a second chance, never extrapolate from ACKs. */
    if(!strong) goal=smaller(goal,(int)((int64_t)c->incoming*(burst ? 8 : 5)/2));
    if(goal<=r) return;
    u->desired=larger(goal,u->desired);
    u->action=MIX_PROBE;
    u->good=0;
    c->ul_probe_wait=strong && c->extra<=22 ? 1 : strong || growing || burst ? 2 : 3;
}
/* A quiet local queue can coexist with congestion beyond ccmni. Only
 * trim unused UL headroom on sustained data, not ACKs or a TCP trough.
 * A single urgent RTT sample already represents agreement by two peers. */
static int urgent_rtt(const struct control *c)
{
    return c->extra>=250 || (c->rtt>=350 && c->extra>=80);
}
static void bearer_guard(struct control *c,int rate,int fresh)
{
    struct lane *u=&c->lane[UP];
    int peak=larger(u->speed,u->prior);
    int urgent=fresh && urgent_rtt(c);
    int evidence=fresh && (urgent || c->extra>=120) && c->ul_demand>=2 &&
        peak>=1500 && !c->wifi_hot && !c->memdrops && !c->wire_drops &&
        smaller(u->speed,u->prior)>=peak*65/100 && c->delay<12 && u->load<70;
    c->ul_slow=evidence ? smaller(6,c->ul_slow+1) : 0;
    if(!evidence || (!urgent && (c->ul_slow<3 || u->cooldown || u->wait)) ||
       u->action==LIMIT || u->desired!=rate || peak>=rate*80/100) return;
    int next=larger(peak*(urgent ? 100 : 110)/100,
                    rate*(urgent ? 65 : c->extra>=175 ? 82 : 90)/100);
    next=larger(smaller(c->cap[UP],floor_rate[UP]),next);
    if(next>=rate) return;
    u->desired=next;
    u->action=urgent ? EMERGENCY : ALIGN;
    u->bad=rate;
    u->ttl=6;
    u->wait=1;
    u->cooldown=2;
    u->good=c->ul_good=c->ul_slow=0;
}
#include "balance.h"
static void decide(struct control *c,const struct link_stat now[],
                   const struct link_stat old[],int busy,const int ms[],int probed)
{
    if(probed) {
        latency(c,ms,!busy);
        c->missing=c->votes>=2 ? 0 : smaller(c->missing+1,1000);
    }
    int fresh=probed && c->votes>=2;
    c->high=busy && fresh && c->extra>=TARGET ? smaller(1000,c->high+1) : 0;
    for(int i=0;i<DIRS;i++) evidence(c,i,now,old,fresh);
    struct lane *d=&c->lane[DOWN],*u=&c->lane[UP];
    int guard=duplex_guard(c,now,old,fresh);
    if(c->settle) c->settle--;
    /* Isolated jitter just above the 25 ms target is common on NR.
     * A genuine step, a persistently deep local queue or six seconds of
     * sustained inflation retains the original protection. */
    int urgent=fresh && urgent_rtt(c);
    int shared=fresh && c->extra>=TARGET && c->extra<50 && c->high<12;
    /* Don't ratchet down both rates for ordinary NR jitter while real
     * uploads and downloads coexist. A persistent queue or high absolute
     * RTT immediately releases this exception. */
    int spare=fresh && c->duplex && c->ul_demand>=2 && c->extra>=TARGET &&
              c->extra<=65 && c->rtt<300 && !c->wifi_hot && !c->wifi_wait &&
              c->delay<10 && c->down_delay<12 && !c->deep[DOWN] && !c->deep[UP] &&
              !c->memdrops && !c->wire_drops && !c->settle;
    int pick=d->score>u->score ? DOWN : UP;
    int surge_up=u->bulk && u->speed>larger(3000,u->prior*2) && u->avg_size>=320;
    int surge_down=d->bulk && d->speed>larger(16000,d->prior*2) && d->avg_size>=320;
    if(surge_up!=surge_down) {
        pick=surge_up ? UP : DOWN;
        c->lane[pick].transition=0;
        c->lane[1-pick].transition=3;
    } else if(u->transition>1 && d->bulk) pick=DOWN;
    else if(d->transition>1 && u->bulk) pick=UP;
    else if(d->score && u->score && abs(d->score-u->score)<12) pick=1-c->last_dir;
    for(int i=0;i<DIRS;i++) {
        struct lane *l=&c->lane[i];
        int r=now[i].rate,cap=c->cap[i];
        int switching=l->transition>0;
        if(l->transition) l->transition--;
        int fading=l->prior && l->speed<l->prior/2 && !l->queued;
        int joint=c->extra>=110 && d->pressure && u->pressure && d->since>2 && u->since>2;
        l->action=busy ? HOLD : IDLE;
        if(switching) l->high=0;
        else if(fresh) l->high=(c->extra>=TARGET && l->bulk && !fading) ? smaller(l->high+1,256) : 0;
        else if(c->missing>1) l->high=0;
        if(r>cap || l->uncapped) {
            l->desired=l->uncapped ? start_rate(i,cap) : cap;
            l->uncapped=0;
            l->action=LIMIT;
            l->good=0;
        } else if(!fresh) {
            l->action=!probed ? IDLE : c->missing>=4 ? MISSING : LEARN;
            if(c->missing>=24 && probed && l->pressure) {
                /* A filtered probe must not lock a formerly slow link at
                 * the floor. Do not probe past startup without RTT. */
                l->desired=larger(r,smaller(start_rate(i,cap),r+r/10));
                if(l->desired>r) l->action=FALLBACK;
            }
            l->good=0;
        } else if(i==DOWN && guard) {
            l->action=MIX_HOLD;
            l->good=0;
            l->high=0;
        } else if(i==UP && (c->duplex || c->ul_demand) && l->load<70 && !l->pressure) {
            /* Hold through short spikes, including 27 -> 87 -> 43 ms on
             * the Lab81 USB trace. bearer_guard handles sustained delay. */
            l->action=HOLD;
            l->good=0;
        } else if(urgent && l->bulk && !fading && (!switching || i==UP) &&
                  (l->pressure || c->deep[i]>=2) && l->since>=2 &&
                  (i==DOWN || c->ul_demand>=2)) {
            l->good=0;
            l->desired=cut(c,i,r,0);
        } else if(switching && !fading && i==UP && c->duplex && c->payload>=512 &&
                  l->load>=82 && !l->wait && c->extra<=20) {
            /* A DL surge used to suppress genuine simultaneous UL demand. */
            l->desired=rise(c,i,r);
            if(l->desired>r) l->action=MIX_PROBE;
        } else if(switching || fading) {
            l->action=SWITCH;
            l->good=0;
        } else if(l->wait) {
            l->good=0;
        } else if(spare) {
            if(i==DOWN && c->extra<=42) l->desired=rise(c,i,r);
            else l->good=0;
        } else if(l->high>=2 && (pick==i || joint)) {
            l->good=0;
            int mild=shared && c->deep[i]<2;
            if(mild && (c->settle || l->high<(c->extra<35 ? 5 : 3)))
                l->action=VERIFY_DELAY;
            else
                l->desired=cut(c,i,r,mild);
        } else if(c->extra<=20 || (i==DOWN && c->extra<TARGET)) {
            l->desired=rise(c,i,r);
            if(i==UP && c->duplex && c->payload>=512 && l->desired>r)
                l->action=MIX_PROBE;
        } else l->good=0;
    }
    if(fresh && c->extra>=85) c->headroom=c->keep=0;
    wifi_relief(c,now[DOWN].rate,fresh);
    bearer_guard(c,now[UP].rate,fresh);
    upload_probe(c,now,fresh);
    balance(c,now,guard);
    ap_guard(c,now,fresh);
    mixed_bounds(c,now);
}
