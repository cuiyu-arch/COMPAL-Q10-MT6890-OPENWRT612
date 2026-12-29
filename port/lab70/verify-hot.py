"""Check independent test windows captured with the matching Lab69 ABI."""
from pathlib import Path
import re, json, sys
base=Path(sys.argv[1])
def read(name):return (base/(name+'.txt')).read_text(encoding='utf8')
def field(name,k):return int(re.search(r'\b'+k+r'=(\d+)',read(name))[1])
def ports(name):return set(re.findall(r'^flow=\d+ src=[.\d]+:(\d+) .*?state=bound ',read(name),re.M))
def results(name):
    a=json.loads((base/(name+'.json')).read_text())
    assert all(v['status']==200 for v in a)
    return {str(v['port']) for v in a}
# No polling snapshots are counted twice.
n=p=ip=0
for name in ['04-rst-stop','01-history','01-stop','08-stop','10-stop']:
    def v(k):return field(name,k)
    assert v('submitted')==v('reclaimed')==v('mdma_seen')>0
    assert v('published_total')==v('retired_total')>0
    assert v('dirty')==v('quiet_failed')==v('pinned')==v('observing')==v('enabled')==0
    assert v('qdma_idle')==1
    n+=v('submitted');p+=v('published_total');ip+=v('hw_ip_bytes')
    assert v('mdma2_bytes')==ip and v('mdma3_bytes')==0
assert field('01-history','software_same_seq')>=1
assert field('01-history','late_reclaim')==field('01-history','late_mdma')==1
assert read('01-https').count('status=200')==4
assert set(re.findall(r' src=(\S+)',read('01-history')))==set(re.findall(r' src=(\S+)',read('01-stop')))
assert field('08-dlonly','published_total')==0
assert field('08-stop','published_total')==2
assert len(results('08-get'))==4
assert ports('08-select0')==results('08-post')
assert len(ports('08-select0'))==2 and not ports('08-select0') & results('08-get')
assert len(results('04-rst-result'))==4
assert field('10-full','full_waits')==2 and field('10-stop','full_bypass')>0
wall=[float(s.split()[1]) for s in read('10-wall').splitlines()]
assert wall[-1]<2 and field('10-stop','ct_gone')>=2
assert ports('10-freed'+str(len(wall)-1))==results('10-result')==ports('10-resume')
assert field('10-stop','idle_retired')>=1
assert all('http=200 size=800000' in read('10-'+k) for k in ['v4','v6'])
assert field('11-restore','hard_drop')==0 and field('11-restore','flow_stalls')==0
assert 'temp_removed' in read('11-restore') and 'unloaded' in read('11-restore')
assert 'active' in read('11-restore')
for line in read('70-baseline').splitlines():
    if ' /etc/config/firewall' in line or re.fullmatch('[0-9a-f-]{36}',line):
        assert line in read('11-restore')
print(dict(mdmas=n,published=p,retired=p,hw_ip_bytes=ip,replaced_s=wall[-1],
           soft_drops=field('11-restore','soft_drop')-field('70-baseline','soft_drop')))
