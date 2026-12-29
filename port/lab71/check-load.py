"""Offline validation for the paired 4+4 HTTPS runs in the Lab70 study."""
from pathlib import Path
import sys, json, re
base=Path(sys.argv[1])
trials=[json.loads(f.read_bytes()) for f in sorted(base.glob('0[45]-??.json'))]
assert len(trials)==6
for mode in 'SH':
    runs=[x for x in trials if x['tag'].endswith(mode)]
    dur=0
    print(mode)
    for x in runs:
        d=x['delta']
        assert x['ok'] and len(x['rows'])==8
        assert not any(d[k] for k in ['hard_drop','tx_pressure','flow_stalls'])
        assert all(r['code']==200 and (r['size']==r['n'] if r['direction']=='D' else r['size']==0) for r in x['rows'])
        pp=[r['port'] for r in x['rows'] if r['direction']=='D']
        hits=[l.split() for l in (base/(x['tag']+'-hits.txt')).read_text().splitlines() if l and l[0].isdigit() and int(l.split()[3]) in pp]
        if mode=='H':
            assert len(hits)==4 and all(int(l[5])>0 for l in hits)
            text=(base/(x['tag']+'-stop.txt')).read_text()
            assert 'selected=4 published_total=4 retired_total=4' in text
            assert 'dirty=0 quiet_failed=0' in text and 'qdma_idle=1' in text
            assert d['submitted']==d['reclaimed']==d['mdma_seen']>0
            assert set(int(i) for i in re.findall(r'flow=\d+ src=[0-9.]+:(\d+)',text))=={r['port'] for r in x['rows'] if r['direction']=='U'}
        else:
            assert not hits and d.get('mdma2_bytes',0)==0
        dur+=max(r['end'] for r in x['rows'])-min(r['start'] for r in x['rows'])
        print(x['tag'],x['U'],x['D'],x['cpu'],len(hits), d.get('mdma_seen',0),d['soft_drop'])
    for direction in 'UD':
        n=sum(r['n'] for x in runs for r in x['rows'] if r['direction']==direction)
        seconds=sum(x[direction+'time'] for x in runs)
        print(direction,n,round(seconds,4),round(n*8e-6/seconds,4))
    add=lambda key:sum(x['delta'].get(key,0) for x in runs)
    print('CPU',100*add('busy')/add('total'),'busy ticks',add('busy'),'ticks',add('total'),'MDMA',add('mdma_seen'),add('mdma2_bytes'))
    print('combined Mbps',sum(r['n'] for x in runs for r in x['rows'])*8e-6/dur)
for k in ['MemAvailable','Slab','SUnreclaim','Shmem','AnonPages']:
    counts=[int(m[1]) for f in base.glob('0[45]-??-*.txt') if (m:=re.search('^'+k+r':\s*(\d+)',f.read_text(),re.M))]
    print(k,len(counts),min(counts),max(counts))
