"""No TS-only battery classification. Scope this overlay to ordinary Q10."""
from pathlib import Path
import sys
base=Path(sys.argv[1])/'drivers/q10'
def edit(f,*pairs):
    p=base/f
    s=p.read_text()
    for a,b in pairs:
        assert s.count(a)==1,(f,a,s.count(a))
        s=s.replace(a,b)
    p.write_text(s)
(base/'supply.inc').write_bytes(Path(__file__).with_name('supply.inc').read_bytes())
edit('q10_power.c',('bool early,role_changing,early_auto;', 'bool early,role_changing,early_auto,input_only;'),
     ('q->presence==0,q->presence==0 && q->requested','q->input_only,q->input_only && q->requested'))
edit('policy.c',(' if(v<0)return v;', ' if(v<0)return v;\n if(q->input_only)return -EBUSY;'),
     ('if(q->presence==0)goto reset;', 'if(q->input_only || q->presence!=1)goto reset;'))
old=(base/'reference.c').read_text()
edit('reference.c',
 (old[old.index('/* GLO_023.040'):old.index('static int snapshot')], ''),
 (old[old.index(' if(q->ts_raw>256){'):old.index(' q->ref_te=q->presence;')],''' if(q->input_only || q->ts_raw>256 || q->ntc_mc==-999999){
  q->presence=-1;
  if(q->ts_raw>256 && q->absent_count<2)q->absent_count++;
  if(q->ts_raw<=256)q->absent_count=0;
 }else{
  q->presence=1;q->seen_battery=true;q->absent_count=0;
 }
'''),
 ('  if(q->gauge)return -ENODATA;\n',''),
 ('q->sampled=0;q->bare_init=false;', 'q->sampled=0;q->absent_count=0;q->bare_init=false;'),
 ('if(q->presence<0){phase(q,CHARGER,300);return;}', '''if(q->presence<0){
  if(prepare_input_only(q)){phase(q,CHARGER,1000);return;}
  if(!q->bare_ms)q->bare_ms=boot_ms();
 }'''),
 ('(q->presence==0 && q->bare_init)', '(q->input_only && supply_only_ok(q))'),
 ('q->board=q->presence==0;', 'q->board=q->input_only;'),
 ('q->presence==0 && q->bare_init && q->requested', 'q->input_only && supply_only_ok(q) && q->requested'),
 ('(q->presence<0 || (!q->presence && !q->bare_init && cc==2 && !id && (pg&0x80)))',
  '(q->presence<0 && !q->input_only && q->absent_count<2)'),
 ('if(q->stopping || q->suspended)goto done;', '''if(q->stopping || q->suspended)goto done;
 if(q->input_only){
  int charge=rd(q,2);
  if(charge<0 || (charge&1)){
   cell_field(q,2,1,0);
   if(q->requested && port_reset(q,"charge-interlock"))q->reset_pending=true;
   goto again;
  }
 }'''),
 ('if(mode==1 || q->presence!=1 || q->bare_written)', 'if(mode==1 || q->presence!=1 || q->input_only)'),
 (' n+=sysfs_emit_at(buf,n,"early_auto=',r''' n+=sysfs_emit_at(buf,n,"input_only=%d\n",q->input_only);
 n+=sysfs_emit_at(buf,n,"early_auto='''),
 ('if(!q->ready || mode==2 || !q->sw', 'if(!q->ready || mode==2 || q->input_only || !q->sw'))
edit('fast.c',
 ('/* Keep the same interlocks', '#include "supply.inc"\n/* Keep the same interlocks'),
 ('q->board=q->presence==0 && q->bare_init;', 'q->board=q->input_only;'),
 ('if(q->raw!=4 || q->junction>600)', 'if(q->raw!=4 || !supply_only_ok(q))'),
 ('(c2&3)!=3','(c2&3)!=(q->board?2:3)'),
 (' q->requested=true;', ''' if(q->board && !supply_only_ok(q))return -EAGAIN;
 q->requested=true;'''),
 ('if(q->presence!=0 || !q->bare_init)return "board-state";','if(!supply_only_ok(q))return "charge-interlock";'),
 ('\n if(q->limit_fault){', '''\n if(q->board && !supply_only_ok(q)){
  if(release_dpdm(q))q->reset_pending=true;
  phase(q,WAIT,1000);return;
 }
 if(q->limit_fault){'''))
print("PASS input-only interlock, no inferred battery absence")
