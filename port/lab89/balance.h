/* Shared RTT cannot identify the congested direction. A backlogged LAN
 * shaper dropping traffic that is still arriving at the set rate must
 * not repeatedly infer a lower radio capacity from its own departures. */
static int duplex_guard(struct control *c,const struct link_stat n[],
                        const struct link_stat old[],int fresh)
{
    struct lane *d=&c->lane[DOWN],*u=&c->lane[UP];
    int bulk=fresh && c->ul_demand>=2 && c->payload>=4000 &&
             u->speed>=4000 && d->bulk && c->cell_rx>0;
    int local=n[DOWN].drops>old[DOWN].drops || c->down_wire_drops>0 ||
              (c->down_delay>=12 && c->deep[DOWN]>=2);
    if(c->mix_wait) --c->mix_wait;
    if(!bulk) {
        c->mix_count=c->mix_service=c->mix_wait=c->mix_slow=0;
        c->mix_peak[DOWN]=c->mix_peak[UP]=0;
        return 0;
    }
    int service=smaller(u->speed,c->incoming);
    c->mix_peak[UP]=larger(c->mix_peak[UP],smaller(service,n[UP].rate));
    c->mix_peak[DOWN]=larger(c->mix_peak[DOWN],smaller(d->speed,n[DOWN].rate));
    c->mix_service=c->mix_service ? (3*c->mix_service+service)/4 : service;
    c->mix_count=local ? smaller(16,c->mix_count+1) : 0;
    c->mix_slow=local && c->extra>=85 ? c->mix_slow+1 : 0;
    /* Re-evaluate a persistently inflated path even when the LAN queue
     * is full. Do not wait for the emergency threshold indefinitely. */
    if(c->mix_slow>=8) { c->mix_slow=0;return 0; }
    if(c->mix_slow>=3 && c->extra>=150) return 0;
    /* Never suppress emergency response, sustained AP congestion, a
     * change of bearer, or evidence that the sender cannot fill CAKE. */
    if(urgent_rtt(c) || c->wifi_hot || c->wifi_wait ||
       c->mix_count<2 || c->cell_rx<d->speed*9/10 ||
       (c->cell_rx<n[DOWN].rate*85/100 && c->down_delay<18) ||
       c->extra<25 || c->deep[UP]>=2 || c->delay>=18)
        return 0;
    return 1;
}

/* A cut immediately becomes the next sample's max departure rate.
 * Bound successive cuts relative to service in this same transfer,
 * not the configured AMBR. Permit deeper emergency cuts. Abandon
 * the reference on a real fall in arrivals, AP stress or a new path. */
static void mixed_bounds(struct control *c,const struct link_stat n[])
{
    if(c->wifi_hot || c->wifi_wait) {
        c->mix_peak[DOWN]=0;
        return;
    }
    for(int i=0;i<DIRS;i++) {
        struct lane *l=&c->lane[i];
        int arrival=i==DOWN?c->cell_rx:c->incoming;
        int rate=n[i].rate;
        if(!c->mix_peak[i] || l->action==LIMIT) continue;
        if(arrival<rate*75/100 && l->speed<rate*75/100 && !l->queued) {
            c->mix_peak[i]=0;
            continue;
        }
        if(!c->mix_count || l->desired>=rate) continue;
        int pct=urgent_rtt(c)?40:c->extra>=150?55:70;
        int floor=smaller(rate,smaller(c->cap[i],c->mix_peak[i]*pct/100));
        if(l->desired<floor) {
            l->desired=floor;
            if(floor==rate) l->action=MIX_HOLD;
        }
    }
}

/* Close only demonstrably unused upload headroom, in bounded steps.
 * Allow the result to settle before another probe. A slow direction
 * must always retain the normal emergency/AMBR and recovery paths. */
static void balance(struct control *c,const struct link_stat n[],int guard)
{
    struct lane *u=&c->lane[UP];
    int rate=n[UP].rate;
    if(u->action==LIMIT) return;
    /* A shared delay signal with continuous LAN drops is insufficient
     * evidence for repeatedly cutting a busy upload. Require a local
     * upload queue or urgent delay to go below recent service. */
    if(c->mix_count>=2 && !urgent_rtt(c) && c->delay<18 &&
       u->desired<rate && c->mix_service>0) {
        int floor=smaller(rate,c->mix_service*95/100);
        if(u->desired<floor) {
            u->desired=floor;
            if(floor==rate) u->action=MIX_HOLD;
        }
    }
    if(!guard || u->desired<rate) return;
    if(c->extra>=50 && c->mix_count>=3 && !c->mix_wait &&
       c->delay<10 && u->load<80 && !c->memdrops && !c->wire_drops) {
        int ref=larger(c->mix_service,larger(u->speed,u->prior));
        int target=larger(rate*90/100,ref*110/100);
        target=larger(target,smaller(floor_rate[UP],c->cap[UP]));
        if(target<rate) {
            u->desired=target;
            u->action=ALIGN;
            u->bad=rate;
            u->ttl=6;
            u->cooldown=3;
            c->mix_wait=4;
            c->settle=4;
            c->ul_good=u->good=0;
            return;
        }
    }
    if(u->desired>rate && (c->extra>=50 || c->mix_wait)) {
        u->desired=rate;
        u->action=HOLD;
        c->ul_good=u->good=0;
    }
}

/* Outside duplex, corroborate an AP bottleneck with sustained depth
 * AND loss at the BE leaf. A single burst, ACKs or low Wi-Fi share
 * alone are insufficient. Keep checking when the shaper is wide open. */
static void ap_guard(struct control *c,const struct link_stat n[],int fresh)
{
    struct lane *d=&c->lane[DOWN];
    int service=c->wifi_tx,r=n[DOWN].rate;
    int full=fresh && !c->duplex && d->bulk && d->speed>=8000 &&
             service>=d->speed/2 && service<=d->speed*5/4 &&
             c->wifi_delay>=15 && c->wifi_drops>=12;
    if(!full) { c->ap_epochs=c->ap_rate=0;return; }
    c->ap_rate=c->ap_rate?(3*c->ap_rate+service)/4:service;
    c->ap_epochs=smaller(c->ap_epochs+1,16);
    if(c->ap_epochs<2 || d->action==LIMIT || d->desired<r) return;
    int target=larger(c->ap_rate*105/100,d->speed*85/100);
    int next=larger(larger(target,r*90/100),smaller(floor_rate[DOWN],c->cap[DOWN]));
    d->desired=smaller(next,r);
    d->action=next<r?WIFI_EASE:WIFI_HOLD;
    d->cooldown=2;
    d->good=0;
}
