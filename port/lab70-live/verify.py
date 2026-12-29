"""Check the lab70 post-flash captures locally. Pass the directory containing 00-start.txt."""
from pathlib import Path
from statistics import median
import re,sys,json
base=Path(sys.argv[1])
def data(n):
    return (base/n).read_text(encoding='utf-8-sig')
def fields(t):
    return {k:int(v) for k,v in re.findall(r'\b(\w+)=(\d+)\b',t)}
totals={k:0 for k in ('submitted','reclaimed','mdma_seen','published_total','retired_total','hw_ip_bytes')}
for file in ['01-history.txt','01-stop.txt','02-stop.txt']+[f'03-U{i}H-stop.txt' for i in (1,2,4,7)]:
    t=data(file)
    d=fields(t)
    assert d['submitted']==d['reclaimed']==d['mdma_seen']>0
    assert d['published_total']==d['retired_total']==4
    assert d['dirty']==d['quiet_failed']==0 and d['qdma_idle']==1
    assert t.count('final_header=00000000')==t.count('slot_retired=1')==4
    for k in totals:totals[k]+=d[k]
assert fields(data('01-history.txt'))['software_same_seq']==1
print('Hardware',totals)
a=fields(data('00-full.txt').split('#!/bin/sh')[0])
if 'tail_expired' not in a:a=fields(data('00-full.txt'))
b=fields(data('09-status.txt'))
keys=['tcp_closed_drop','tcp_drain_drop','tail_expired','tail_unsynced']
for d in (a,b):
    assert d['edma_rx']==d['lan_queued']+d['edma_drops']
    assert d['edma_drops']==d['soft_drop']==sum(d[k] for k in keys)
    assert d['hard_drop']==d['tx_pressure']==0
print('Delta',{k:b[k]-a[k] for k in ['edma_rx','lan_queued','soft_drop','flow_stalls']+keys})
for direction in ('U','D'):
    for mode in ('S','H'):
        valid=[]
        for f in sorted(base.glob('0[34]*-'+direction+'?'+mode+'.json')):
            d=json.loads(data(f.name))
            if not d['ok']:continue
            assert len(d['rows'])==4 and all(r['status']==200 for r in d['rows'])
            assert not any(d['delta'][k] for k in ['flow_stalls','hard_drop','tx_pressure'])
            valid.append(d)
        size=sum(r['size'] for d in valid for r in d['rows'])
        seconds=sum(d['elapsed'] for d in valid)
        hit=[d['delta']['mdma2_bytes' if direction=='U' else 'usb_ip_bytes'] for d in valid]
        if mode=='S':assert sum(hit)==0
        print(direction+mode,'payload',size,'seconds',round(seconds,4),'Mbps',round(8e-6*size/seconds,4),
              'median',median(d['mbps'] for d in valid),'per-run',[d['mbps'] for d in valid],
              'CPU median',median(d['cpu_pct'] for d in valid),'HW bytes',hit)
