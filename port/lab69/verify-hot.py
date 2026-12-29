"""Check captured data from a Lab69 resident-fault run without another flash."""
import re,sys
from pathlib import Path
e=Path(sys.argv[1])
def lines(name):
    return (e/(name+'.txt')).read_text().splitlines()
def info(line):
    return dict(re.findall(r'(\w+)=([^\s]+)',line))
def counters(name):
    result={}
    flows={}
    for line in lines(name):
        if line.startswith('flow='):
            f=info(line)
            flows[f['src']]=f
        elif not line.startswith('enabled=') and not line.startswith('automatic=') and not line.startswith(('resident=','submitted=','mdma_start=')):
            continue
        else:
            result.update(info(line))
    return result,flows
a,f=counters('01-history')
b,g=counters('01-stop')
assert a['reason']=='simulated-timeout-after-submit'
assert a['late_reclaim']==a['late_mdma']=='1'
assert a['software_same_seq']=='1' and int(a['software'])>0
assert all(int(i['sw'])>0 for i in f.values())
assert len(f)==4 and f.keys()==g.keys()
for v in [a,b]:
    assert v['submitted']==v['reclaimed']==v['mdma_seen']
    assert v['published_total']==v['retired_total']=='4'
    assert v['pinned']==v['dirty']==v['quiet_failed']=='0'
    assert v['resident']==v['qdma_idle']=='1'
assert all(int(i['tx'])>0 and i['tx']==i['done']==i['mdma'] for i in g.values())
assert int(b['renewals'])>0
assert sum('status=200' in l for l in lines('01-https'))==4
assert any(l.startswith('t=') and float(info(l)['t'])>60 and 'reason=armed' in l for l in lines('01-events'))
assert 'reason=heartbeat-expired' in lines('02-heartbeat')[0]
assert 'hard_drop=0 ' in '\n'.join(lines('03-final'))
print('Recovered',a['submitted'],'+',b['submitted'],'hardware segments,',a['software'],'software. 4 HTTPS OK.')
