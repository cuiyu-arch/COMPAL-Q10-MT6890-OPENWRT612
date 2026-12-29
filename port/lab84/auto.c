#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include "cake.h"
#include "probe.h"
#define BASE "/tmp/q10/sqm/"

static void mobile_rx(const char *wan,struct link_stat *down)
{
    char path[96];
    unsigned long long bytes;
    snprintf(path,sizeof(path),"/sys/class/net/%s/statistics/rx_bytes",wan);
    FILE *f=fopen(path,"r");
    down->valid=f && fscanf(f,"%llu",&bytes)==1;
    down->mobile=down->valid ? bytes : 0;
    if(f) fclose(f);
}

static int owner(const char *dev)
{
    char name[16];
    int wi,bi;
    FILE *f=fopen(BASE "howner","r");
    if(!f) return 0;
    int ok=fscanf(f,"%15s %d %d",name,&wi,&bi)==3 && !strcmp(name,dev) &&
        wi==index_of[UP] && bi==index_of[DOWN] &&
        wi==(int)if_nametoindex(dev) && bi==(int)if_nametoindex("br-lan");
    fclose(f);
    return ok;
}
static int update_limits(struct control *c)
{
    static unsigned old_cid,old_stamp;
    int wi,bi,cap[2],src;
    unsigned cid,stamp;
    FILE *f=fopen(BASE "limits","r");
    if(!f) return 0;
    int n=fscanf(f,"%d %d %d %d %d %u %u",&wi,&bi,&cap[0],&cap[1],&src,&cid,&stamp);
    fclose(f);
    if(n!=7 || wi!=index_of[UP] || bi!=index_of[DOWN] || src<0 || src>3) return 0;
    for(int i=0;i<DIRS;i++)
        if(cap[i]<300000 || cap[i]>10000000 || (!(src&(1<<i)) && cap[i]!=fallback[i])) return 0;
    if(old_cid && cid && (cid!=old_cid || stamp!=old_stamp)) {
        /* Same netdev, new bearer. A prior radio baseline no longer applies. */
        *c=(struct control){.rtt=-1,.extra=-1,.baseline=-1,.rebind=1};
        for(int i=0;i<DIRS;i++) c->lane[i].uncapped=1;
    }
    if(cid) { old_cid=cid;old_stamp=stamp; }
    for(int i=0;i<DIRS;i++) {
        struct lane *l=&c->lane[i];
        if(c->cap[i] && cap[i]!=c->cap[i]) {
            if(i==UP) c->ul_good=c->ul_loss=c->ul_probe_wait=c->ul_demand=c->ul_slow=0;
            l->bad=0;
            l->peak=smaller(l->peak,cap[i]);
            l->learned=smaller(l->learned,cap[i]);
        }
        c->cap[i]=cap[i];
    }
    c->source=src;
    return 1;
}

/* Append numeric records only, in tmpfs. Two bounded generations cover a
 * background tab or a closed browser and survive a controller restart. */
static void record(const struct control *c,const struct link_stat now[],
                   int v6,int probed,int64_t at)
{
    struct stat st;
    if(!stat(BASE "trace",&st) && st.st_size>=131072 &&
       rename(BASE "trace",BASE "trace.old")) return;
    FILE *f=fopen(BASE "trace","a");
    if(!f) return;
    const struct lane *d=&c->lane[DOWN], *u=&c->lane[UP];
    fprintf(f,"%lld %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %u %u %d %d %d %u %u %d %d %d %d %d %d %d %u %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n",
            (long long)at,c->cap[0],c->cap[1],c->source,now[0].rate,now[1].rate,
            d->speed,u->speed,d->action,u->action,probed?c->rtt:-1,c->baseline,
            probed?c->extra:-1,probed?c->votes:0,v6,d->learned,u->learned,
            d->bad,u->bad,d->score,u->score,now[0].backlog,now[1].backlog,d->avg_size,u->avg_size,
            c->cell_rx,now[0].drops,now[1].drops,d->guard,u->guard,
            c->incoming,c->payload,c->ack_rate,c->acks,c->memdrops,now[UP].memory,
            c->wifi_tx,c->wifi_over,now[DOWN].wifi.ifindex ? (int)now[DOWN].wifi.qlen : -1,
            c->wifi_busy,c->duplex,c->delay,c->wire_drops,
            now[UP].has_mix && now[UP].mix.wire_limit<INT32_MAX ? (int)now[UP].mix.wire_limit : -1,
            c->down_delay,c->settle,c->down_memdrops,c->down_wire_drops,
            now[DOWN].has_burst && now[DOWN].burst.wire_limit<INT32_MAX ? (int)now[DOWN].burst.wire_limit : -1,
            now[DOWN].memory ? (int)now[DOWN].memory : -1,
            now[DOWN].has_burst ? (int)now[DOWN].burst.used : -1,
            now[DOWN].has_burst ? (int)now[DOWN].burst.peak : -1,c->wifi_delay,c->wifi_drops);
    fclose(f);
}
static void publish(const struct control *c,const struct link_stat now[],int v6)
{
    FILE *f=fopen(BASE "auto.tmp","w");
    if(!f) return;
    int rc=fprintf(f,"ar_down=%d ar_up=%d ar_rx=%d ar_tx=%d ar_down_state=%d ar_up_state=%d "
                  "ar_rtt=%d ar_base=%d ar_extra=%d ar_peers=%d ar_v6=%d ar_time=%lld "
                  "ar_dl_cap=%d ar_ul_cap=%d ar_source=%d ar_dl_ok=%d ar_ul_ok=%d ar_dl_hi=%d ar_ul_hi=%d\n",
                  now[DOWN].rate,now[UP].rate,c->lane[DOWN].speed,c->lane[UP].speed,
                  c->lane[DOWN].action,c->lane[UP].action,c->rtt,c->baseline,c->extra,c->votes,v6,
                  (long long)(millis()/1000),c->cap[0],c->cap[1],c->source,
                  c->lane[0].learned,c->lane[1].learned,c->lane[0].bad,c->lane[1].bad);
    if(!fclose(f) && rc>0) rename(BASE "auto.tmp",BASE "auto");
}
/* The q10-sqm supervisor owns creation and removal. This worker can only
 * change a live matching CAKE handle, and never writes to flash or UCI. */
int main(int argc,char **argv)
{
    if(argc==4 && !strcmp(argv[1],"--seed")) {
        int d=atoi(argv[2]),u=atoi(argv[3]);
        if(d<=0 || d>10000000 || u<=0 || u>10000000) return 2;
        int a=start_rate(DOWN,d),b=start_rate(UP,u);
        printf("%d %d %d %d\n",a,b,window_bytes(DOWN,a),window_bytes(UP,b));
        return 0;
    }
    if(argc!=4 || (strcmp(argv[1],"ccmni2") && strcmp(argv[1],"ccmni3"))) return 2;
    const char *wan=argv[1];
    if(prctl(PR_SET_PDEATHSIG,SIGTERM) || getppid()==1) return 2;
    index_of[UP]=atoi(argv[2]);
    index_of[DOWN]=atoi(argv[3]);
    if(open_netlink() || !owner(wan)) return 2;
    struct control c={.rtt=-1,.extra=-1,.baseline=-1};
    struct probes p={0};
    struct link_stat old[DIRS]={0},now[DIRS]={0};
    if(!snapshot(old) || !update_limits(&c)) return 3;
    mobile_rx(wan,old);
    configure(&p,wan,0);
    publish(&c,old,0);
    int64_t last=millis();
    int busy=0;
    for(unsigned tick=0;;tick++) {
        int ms[PEERS]={0};
        int probe=busy || c.idle<16 || tick%8==0;
        if(probe) query(&p,last);
        collect(&p,last+500,ms);
        int64_t at=millis();
        if(!owner(wan) || !snapshot(now) || !update_limits(&c) || at-last<500 || at-last>3500) return 3;
        mobile_rx(wan,now);
        if(c.rebind) {
            configure(&p,wan,0);
            probe=0;
            c.rebind=0;
            memcpy(old,now,sizeof(old));
        }
        for(int i=0;i<DIRS;i++)
            if(now[i].bytes<old[i].bytes || now[i].rate<1 || now[i].rate>10000000)
                return 3;
        busy=traffic(&c,now,old,(int)(at-last));
        decide(&c,now,old,busy,ms,probe);
        for(int i=0;i<DIRS;i++) {
            int next=c.lane[i].desired;
            unsigned memory=memory_budget(&c,i,next);
            int resize=i==UP && now[i].memory && memory!=now[i].memory;
            if(next==now[i].rate && !resize) continue;
            if(!owner(wan)) return 3;
            if(change_rate(i,next,memory)) {
                now[i].rate=next;
                /* Report both LAN ceilings from the same pre-change sample
                 * as their drops. Keep the legacy UP field post-change. */
                if(i==UP) now[i].memory=memory;
            }
            else c.lane[i].action=ERROR;
        }
        publish(&c,now,p.v6);
        record(&c,now,p.v6,probe,at);
        /* IPv4 first. Give each family enough time to establish baselines
         * after a reconnect. Stale RTTs must not cross path boundaries. */
        if(probe) {
            int answers=!!ms[0]+!!ms[1]+!!ms[2];
            p.miss=answers>=2 ? 0 : p.miss+1;
            if(p.miss>=12) {
                configure(&p,wan,!p.v6);
                memset(c.samples,0,sizeof(c.samples));
                memset(c.base,0,sizeof(c.base));
                c.high=c.votes=0;
                c.lane[DOWN].high=c.lane[UP].high=0;
                c.rtt=c.baseline=c.extra=-1;
            }
        }
        memcpy(old,now,sizeof(old));
        last=at;
    }
}
