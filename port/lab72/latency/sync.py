"""Keep a cleared key exclusively reserved until its barrier is confirmed."""
import sys
from pathlib import Path
p=Path(sys.argv[1])/'q10_qdma_flow.c'
s=p.read_text().replace('MODULE_VERSION("72.6")','MODULE_VERSION("72.7")')
before='''		if (!sync_cache()) {
			spin_unlock_bh(&send_lock);
			return false;
		}
		f->sync_pending = false;'''
assert s.count(before)==1
s=s.replace(before,'''		if (!sync_cache()) {
			spin_unlock_bh(&send_lock);
			/* The validity word has been cleared. Leave sync_pending
			 * and owner[] intact. No flow can reuse this bucket until
			 * identity, barrier and both readbacks have succeeded. */
			if (closing)
				return false;
			if (delayed >= 3) {
				trial.retire_timeout++;
				return false;
			}
			trial.retire_waits++;
			delayed++;
			usleep_range(150, 300);
			continue;
		}
		f->sync_pending = false;''')
p.write_text(s)
p=p.with_name('replay.py')
s=p.read_text().replace('static int busy_once;','static int busy_once, cache_once;').replace('if(off==0xe00 && busy_once>0)', 'if(off==0xf20 && cache_once>0){cache_once--;return 3|BIT(8);}if(off==0xe00 && busy_once>0)')
s=s.replace('int main(void){','''int main(void){
 init();trial.enabled=true;R(PPE0_GLO_CFG)=0;cache_once=1;
 assert(retire_slot(trial.flows[0],false) && trial.retire_waits==1 && trial.retire_resumed==1);
 assert(trial.flows[0]->slot_retired && trial.flows[0]->retire_attempts==1 && trial.cache_rechecks==1);
 assert(!trial.dirty && flushes==1);
 puts("PASS single-key cache barrier retry with one invalidate, no global fallback");
''')
p.write_text(s)
