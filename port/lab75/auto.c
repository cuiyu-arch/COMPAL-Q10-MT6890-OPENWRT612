#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <sys/prctl.h>
#include "cake.h"
#include "probe.h"
#define BASE "/tmp/q10/sqm/"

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
static void publish(const struct control *c,const struct link_stat now[],int v6)
{
    FILE *f=fopen(BASE "auto.tmp","w");
    if(!f) return;
    int rc=fprintf(f,"ar_down=%d ar_up=%d ar_rx=%d ar_tx=%d ar_down_state=%d ar_up_state=%d "
                  "ar_rtt=%d ar_base=%d ar_extra=%d ar_peers=%d ar_v6=%d ar_time=%lld\n",
                  now[DOWN].rate,now[UP].rate,c->lane[DOWN].speed,c->lane[UP].speed,
                  c->lane[DOWN].action,c->lane[UP].action,c->rtt,c->baseline,c->extra,c->votes,v6,
                  (long long)(millis()/1000));
    if(!fclose(f) && rc>0) rename(BASE "auto.tmp",BASE "auto");
}
/* The q10-sqm supervisor owns creation and removal. This worker can only
 * change a live matching CAKE handle, and never writes to flash or UCI. */
int main(int argc,char **argv)
{
    if(argc!=4 || (strcmp(argv[1],"ccmni2") && strcmp(argv[1],"ccmni3"))) return 2;
    const char *wan=argv[1];
    if(prctl(PR_SET_PDEATHSIG,SIGTERM) || getppid()==1) return 2;
    index_of[UP]=atoi(argv[2]);
    index_of[DOWN]=atoi(argv[3]);
    if(open_netlink() || !owner(wan)) return 2;
    struct control c={.rtt=-1,.extra=-1,.baseline=-1};
    struct probes p={0};
    struct link_stat old[DIRS]={0},now[DIRS]={0};
    if(!snapshot(old)) return 3;
    configure(&p,wan,0);
    publish(&c,old,0);
    int64_t last=millis();
    int busy=0;
    for(unsigned tick=0;;tick++) {
        int ms[PEERS]={0};
        int probe=busy || c.idle<5 || tick%12==0;
        if(probe) query(&p,last);
        collect(&p,last+1000,ms);
        int64_t at=millis();
        if(!owner(wan) || !snapshot(now) || at-last<500 || at-last>3500) return 3;
        for(int i=0;i<DIRS;i++)
            if(now[i].bytes<old[i].bytes || now[i].rate<floor_rate[i] || now[i].rate>ceiling[i])
                return 3;
        busy=traffic(&c,now,old,(int)(at-last));
        decide(&c,now,old,busy,ms,probe);
        for(int i=0;i<DIRS;i++) {
            int next=c.lane[i].desired;
            if(next==now[i].rate) continue;
            if(!owner(wan)) return 3;
            if(change_rate(i,next)) now[i].rate=next;
            else c.lane[i].action=ERROR;
        }
        publish(&c,now,p.v6);
        /* IPv4 first. Give each family enough time to establish baselines
         * after a reconnect. Stale RTTs must not cross path boundaries. */
        if(probe) {
            int answers=!!ms[0]+!!ms[1]+!!ms[2];
            p.miss=answers>=2 ? 0 : p.miss+1;
            if(p.miss>=6) {
                configure(&p,wan,!p.v6);
                memset(c.samples,0,sizeof(c.samples));
                memset(c.base,0,sizeof(c.base));
                c.high=c.votes=0;
                c.rtt=c.baseline=c.extra=-1;
            }
        }
        memcpy(old,now,sizeof(old));
        last=at;
    }
}
