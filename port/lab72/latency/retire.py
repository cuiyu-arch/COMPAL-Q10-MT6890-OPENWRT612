"""Retest a short PPE busy indication outside send_lock before global fallback."""
from pathlib import Path
import sys
d=Path(sys.argv[1])
p=d/'q10_qdma_flow.c'
src=p.read_text()
def rep(a,b):
    global src
    assert src.count(a)==1,(a,src.count(a))
    src=src.replace(a,b)
rep('MODULE_VERSION("72.4")','MODULE_VERSION("72.5")')
rep('u32 inflight_idx;', 'u32 inflight_idx, retire_waits, retire_resumed, retire_timeout;')
rep('''	u32 *header;

	while (f->sync_pending''','''	u32 *header;
	unsigned int delayed = 0;

	while (f->sync_pending''')
rep('''		if ((!closing && !trial.enabled) || (fe_read(PPE0_GLO_CFG) & PPE0_BUSY)) {
			spin_unlock_bh(&send_lock);
			return false;
		}''','''		if (!closing && !trial.enabled) {
			spin_unlock_bh(&send_lock);
			return false;
		}
		if (fe_read(PPE0_GLO_CFG) & PPE0_BUSY) {
			/* This flow is disabled and cannot be reused while its
			 * pointer is retained. Let other flows and ACKs progress.
			 * The closing path has its own quiet/retry state machine. */
			spin_unlock_bh(&send_lock);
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
		}''')
rep('''			f->slot_retired = true;''','''			if (delayed)
				trial.retire_resumed++;
			f->slot_retired = true;''')
rep('''	if (trial.simulate) {''','''	if (trial.defer && unlikely(!same_engine())) {
		fallback(f, "engine-changed", &saved);
		return;
	}
	if (trial.simulate) {''')
rep('''	if (err || value >= trial.rx_count) {''','''	if (err || value != (mdma_before + 1 == trial.rx_count ? 0 : mdma_before + 1)) {''')
rep('seq_printf(s, "deferred=',r'''seq_printf(s, "retire_waits=%u retire_resumed=%u retire_timeout=%u\n",
		   trial.retire_waits, trial.retire_resumed, trial.retire_timeout);
	seq_printf(s, "deferred=''')
p.write_text(src)
p=d/'replay.py'
r=p.read_text().replace('static u64 now;', 'static u64 now;\nstatic int busy_once;')
r=r.replace('static u32 fe_read(unsigned int off){ return R(off); }','static u32 fe_read(unsigned int off){ if(off==0xe00 && busy_once>0){busy_once--;return BIT(31);}return R(off); }')
r=r.replace('int main(void){','''int main(void){
 init();trial.enabled=true;R(PPE0_GLO_CFG)=0;busy_once=2;
 assert(retire_slot(&trial.flows[0],false) && trial.retire_waits==2 && trial.retire_resumed==1);
 assert(trial.flows[0].slot_retired && !trial.dirty);
 init();trial.enabled=true;busy_once=0;
 assert(!retire_slot(&trial.flows[0],false) && trial.retire_waits==3 && trial.retire_timeout==1);
 assert(!trial.flows[0].retire_attempts && !flushes && tbl[17092].ipv4_hnapt.info_blk1);
 puts("PASS transient/PPE0 persistent busy during single flow teardown");
''')
p.write_text(r)
