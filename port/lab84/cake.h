/* Inspect both real roots in a single rtnetlink dump. Rate and memory changes use
 * the existing major handle without NLM_F_CREATE or NLM_F_REPLACE. */
#pragma once
#include <sys/socket.h>
#include <linux/rtnetlink.h>
#include <linux/pkt_sched.h>
#include <linux/gen_stats.h>
#include <net/if.h>
#include <string.h>
#include <unistd.h>
#include "control.h"

static const unsigned handles[]={0x74020000U,0x74010000U};
static int index_of[DIRS];
static int wifi_index;
static int channel;
static unsigned serial;
struct request {
    struct nlmsghdr h;
    struct tcmsg t;
    unsigned char space[96];
};
static int open_netlink(void)
{
    struct timeval tv={0,250000};
    if((channel=socket(AF_NETLINK,SOCK_RAW|SOCK_CLOEXEC,NETLINK_ROUTE))<0) return -1;
    return setsockopt(channel,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv));
}
static int transmit(struct request *r)
{
    struct sockaddr_nl dest={.nl_family=AF_NETLINK};
    r->h.nlmsg_seq=++serial;
    return sendto(channel,r,r->h.nlmsg_len,0,(void*)&dest,sizeof(dest))==(int)r->h.nlmsg_len;
}
static struct rtattr *attr(struct request *r,int type,const void *v,int n)
{
    struct rtattr *a=(void*)((char*)r+NLMSG_ALIGN(r->h.nlmsg_len));
    a->rta_type=type; a->rta_len=RTA_LENGTH(n);
    if(n) memcpy(RTA_DATA(a),v,n);
    r->h.nlmsg_len+=RTA_ALIGN(a->rta_len);
    return a;
}
static struct rtattr *find_attr(struct rtattr *a,int len,int type)
{
    for(;RTA_OK(a,len);a=RTA_NEXT(a,len))
        if((a->rta_type & NLA_TYPE_MASK)==type) return a;
    return NULL;
}
static int field(struct rtattr *a,int type,void *out,size_t size)
{
    if(!a) return 0;
    struct rtattr *v=find_attr(RTA_DATA(a),RTA_PAYLOAD(a),type);
    if(!v || RTA_PAYLOAD(v)<size) return 0;
    memcpy(out,RTA_DATA(v),size);
    return 1;
}
static int decode(struct nlmsghdr *h,struct link_stat s[])
{
    if(h->nlmsg_len<NLMSG_LENGTH(sizeof(struct tcmsg))) return 0;
    struct tcmsg *t=NLMSG_DATA(h);
    int i=t->tcm_ifindex==index_of[DOWN] ? DOWN : UP;
    int wifi=wifi_index>0 && t->tcm_ifindex==wifi_index &&
        t->tcm_parent==0x00550003U && t->tcm_handle==0x05540000U;
    if(!wifi && (t->tcm_ifindex!=index_of[i] || t->tcm_parent!=TC_H_ROOT ||
       t->tcm_handle!=handles[i])) return 0;
    struct rtattr *a=TCA_RTA(t);
    int len=TCA_PAYLOAD(h);
    struct rtattr *kind=find_attr(a,len,TCA_KIND);
    struct rtattr *stats=find_attr(a,len,TCA_STATS2);
    uint64_t rate;
    unsigned char basic[12]; /* bytes u64, packets u32, optional padding */
    struct gnet_stats_queue q;
    if(wifi) {
        /* Read the smart profile only. A replaced qdisc must not drive
         * the controller with stale or unrelated interface counters. */
        struct tc_fq_codel_xstats x;
        if(kind && RTA_PAYLOAD(kind)==9 && !memcmp(RTA_DATA(kind),"fq_codel",9) &&
           field(stats,TCA_STATS_BASIC,basic,sizeof(basic)) &&
           field(stats,TCA_STATS_QUEUE,&q,sizeof(q)) &&
           field(stats,TCA_STATS_APP,&x,sizeof(x)) &&
           x.type==TCA_FQ_CODEL_XSTATS_QDISC) {
            struct wifi_stat *w=&s[DOWN].wifi;
            memcpy(&w->bytes,basic,8);
            memcpy(&w->packets,basic+8,4);
            w->ifindex=wifi_index;
            w->over=x.qdisc_stats.drop_overlimit;
            w->qlen=q.qlen;
            w->backlog=q.backlog;
            w->drops=q.drops;
        }
        return 0;
    }
    if(!kind || RTA_PAYLOAD(kind)!=5 || memcmp(RTA_DATA(kind),"cake",5) ||
       !field(find_attr(a,len,TCA_OPTIONS),TCA_CAKE_BASE_RATE64,&rate,sizeof(rate)) ||
       !field(stats,TCA_STATS_BASIC,basic,sizeof(basic)) ||
       !field(stats,TCA_STATS_QUEUE,&q,sizeof(q)) || rate<125 || rate>1250000000ULL)
        return 0;
    memcpy(&s[i].bytes,basic,8);
    memcpy(&s[i].packets,basic+8,4);
    s[i].rate=(int)(rate/125);
    s[i].drops=q.drops;
    s[i].backlog=q.qlen;
    s[i].queued_bytes=q.backlog;
    struct rtattr *app=find_attr(RTA_DATA(stats),RTA_PAYLOAD(stats),TCA_STATS_APP);
    field(app,TCA_CAKE_STATS_MEMORY_LIMIT,&s[i].memory,sizeof(s[i].memory));
    if(i==UP) s[i].has_mix=field(app,0x1079,&s[i].mix,sizeof(s[i].mix));
    else s[i].has_burst=field(app,0x1084,&s[i].burst,sizeof(s[i].burst));
    return 1<<i;
}
static int response(struct link_stat *s)
{
    int found=0;
    for(int reads=0;reads<64;reads++) {
        union { struct nlmsghdr align; char data[32768]; } buf;
        struct sockaddr_nl from={0};
        socklen_t len=sizeof(from);
        int n=recvfrom(channel,buf.data,sizeof(buf.data),MSG_TRUNC,(void*)&from,&len);
        if(n<=0 || n>(int)sizeof(buf.data) || from.nl_pid) return 0;
        for(struct nlmsghdr *h=&buf.align;NLMSG_OK(h,n);h=NLMSG_NEXT(h,n)) {
            if(h->nlmsg_seq!=serial) continue;
            if(h->nlmsg_flags & NLM_F_DUMP_INTR) return 0;
            if(h->nlmsg_type==NLMSG_ERROR)
                return !s && h->nlmsg_len>=NLMSG_LENGTH(sizeof(struct nlmsgerr)) &&
                    !((struct nlmsgerr*)NLMSG_DATA(h))->error;
            if(h->nlmsg_type==NLMSG_DONE) return s && found==3;
            if(s && h->nlmsg_type==RTM_NEWQDISC) found|=decode(h,s);
        }
    }
    return 0;
}
static int snapshot(struct link_stat s[])
{
    struct request r={.h={.nlmsg_len=NLMSG_LENGTH(sizeof(r.t)),
        .nlmsg_type=RTM_GETQDISC,.nlmsg_flags=NLM_F_REQUEST|NLM_F_DUMP}};
    memset(s,0,sizeof(*s)*DIRS);
    wifi_index=if_nametoindex("uap0");
    return transmit(&r) && response(s);
}
static int change_rate(int i,int kbit,uint32_t bytes_max)
{
    struct request r={.h={.nlmsg_len=NLMSG_LENGTH(sizeof(r.t)),
        .nlmsg_type=RTM_NEWQDISC,.nlmsg_flags=NLM_F_REQUEST|NLM_F_ACK},
        .t={.tcm_ifindex=index_of[i],.tcm_handle=handles[i],.tcm_parent=TC_H_ROOT}};
    uint64_t bytes=(uint64_t)kbit*125;
    attr(&r,TCA_KIND,"cake",5);
    struct rtattr *opts=attr(&r,TCA_OPTIONS,NULL,0);
    attr(&r,TCA_CAKE_BASE_RATE64,&bytes,sizeof(bytes));
    attr(&r,TCA_CAKE_MEMORY,&bytes_max,sizeof(bytes_max));
    opts->rta_len=(char*)&r+r.h.nlmsg_len-(char*)opts;
    return transmit(&r) && response(NULL);
}
