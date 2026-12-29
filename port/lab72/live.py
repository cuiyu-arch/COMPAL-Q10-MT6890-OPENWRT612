"""Build a Lab72 hot-loadable module from unchanged release sources."""
from pathlib import Path
from shutil import copyfile
import sys
src=Path(__file__).resolve().parent
dst=Path(sys.argv[1])
dst.mkdir(parents=True,exist_ok=True)
for file in ('Makefile','select.inc','replay.py'):
    copyfile(src/file,dst/file)
body=(src/'q10_qdma_flow.c').read_text()
def change(a,b):
    global body
    assert body.count(a)==1,a
    body=body.replace(a,b)
change('bool recovery_wait,','bool cold_ring, recovery_wait,')
change('static bool same_engine(void)',r'''/* Before the first MDMA completion the MT6890 firmware reports CPU=-1
 * (16 bit), DMA=0. Normalize only the initial empty 4200-entry ring for
 * credit math. Do not write indices, accept other sentinels, or mask resets. */
static u32 ring_cpu(u32 cpu, u32 dma)
{
	if (trial.cold_ring && cpu == 0xffff && !dma && trial.rx_count == 4200)
		return trial.rx_count - 1;
	if (cpu < trial.rx_count)
		trial.cold_ring = false;
	return cpu;
}

static bool same_engine(void)''')
change('if (cpu >= trial.rx_count || mdma_before >= trial.rx_count) {',r'''cpu = ring_cpu(cpu, mdma_before);
	if (trial.cold_ring && cpu == 0xffff && mdma_before == 1) {
		/* The first completion may precede the modem's credit return. */
		trial.ring_bypass++;
		return false;
	}
	if (cpu >= trial.rx_count || mdma_before >= trial.rx_count) {''')
change('trial.mdma_cpu_end >= trial.rx_count ||','ring_cpu(trial.mdma_cpu_end, trial.mdma_end) >= trial.rx_count ||')
change('''if (!same_engine() || fe_read(MDMA_RX_DMA) >= trial.rx_count ||
	    fe_read(MDMA_RX_CPU) >= trial.rx_count)''','''trial.mdma_start = fe_read(MDMA_RX_DMA);
	trial.mdma_cpu_start = fe_read(MDMA_RX_CPU);
	trial.cold_ring = trial.mdma_cpu_start == 0xffff && !trial.mdma_start && trial.rx_count == 4200;
	if (!same_engine() || trial.mdma_start >= trial.rx_count ||
	    ring_cpu(trial.mdma_cpu_start, trial.mdma_start) >= trial.rx_count)''')
change('MODULE_DESCRIPTION(', 'MODULE_VERSION("72.2");\nMODULE_DESCRIPTION(')
change('bool slot_retired,', 'bool sync_pending, slot_retired,')
change('bool cold_ring,', '''u32 cache_waits, cache_rechecks, cache_post, cache_injected;
	bool inject_sync, cold_ring,''')
change('static unsigned int test_quiet_ms;', '''static bool test_cache_defer;
module_param(test_cache_defer, bool, 0600);
MODULE_PARM_DESC(test_cache_defer, "Defer first cache barrier on explicit fault injections only");
static unsigned int test_quiet_ms;''')
change('trial.simulated_ms = min(','''trial.inject_sync = READ_ONCE(test_cache_defer);
		trial.simulated_ms = min(''')
change('''	u32 ctl = fe_read(PPE0_CACHE);

	if (!(ctl & BIT(0)))
		return true;
	if ((ctl & (BIT(8) | BIT(9))) || (fe_read(PPE0_GLO_CFG) & PPE0_BUSY))
		goto fail;''','''	u32 ctl, state;

	/* The busy bit can rise between the pre-check and the invalidation.
	 * Give it a bounded chance to settle. Never pulse over another command. */
	if (read_poll_timeout_atomic(fe_read, state, !(state & PPE0_BUSY),
				     1, 10, false, PPE0_GLO_CFG)) {
		trial.cache_waits++;
		goto fail;
	}
	ctl = fe_read(PPE0_CACHE);
	if (!(ctl & BIT(0)))
		return true;
	if ((ctl & (BIT(8) | BIT(9))) || (fe_read(PPE0_GLO_CFG) & PPE0_BUSY)) {
		trial.cache_waits++;
		goto fail;
	}''')
change('''	if ((fe_read(PPE0_CACHE) ^ ctl) & (BIT(0) | BIT(8) | BIT(9)))
		goto fail;''','''	if ((fe_read(PPE0_CACHE) ^ ctl) & (BIT(0) | BIT(8) | BIT(9))) {
		trial.cache_post++;
		goto fail;
	}''')
change('while (f->retire_attempts < 3)', 'while (f->sync_pending || f->retire_attempts < 3)')
change('''		if (!owns_slot(f, false))
			goto unsafe;
		f->retire_attempts++;
		WRITE_ONCE(*header, 0);
		mb();
		if (!sync_cache())
			goto unsafe;''','''		if (f->sync_pending) {
			/* A private zero written by this transaction is not a new
			 * BIND. Validate the body again without rewriting any word. */
			const u32 *live = (const u32 *)f->slot;
			const u32 *expected = (const u32 *)&f->expected;
			unsigned int w;

			if (f->final_header)
				goto unsafe;
			dma_rmb();
			for (w = 1; w < sizeof(f->expected) / sizeof(u32); w++) {
				u32 diff = READ_ONCE(live[w]) ^ expected[w];

				if (diff) {
					f->changed_word = w;
					f->changed_xor = diff;
					goto unsafe;
				}
			}
			dma_rmb();
			if (READ_ONCE(*header))
				goto unsafe;
			trial.cache_rechecks++;
		} else {
			if (!owns_slot(f, false))
				goto unsafe;
			f->retire_attempts++;
			WRITE_ONCE(*header, 0);
			mb();
			f->sync_pending = true;
		}
		if (trial.inject_sync && !trial.cache_injected) {
			trial.cache_injected++;
			spin_unlock_bh(&send_lock);
			return false;
		}
		if (!sync_cache()) {
			spin_unlock_bh(&send_lock);
			return false;
		}
		f->sync_pending = false;''')
change(r'\tseq_printf(s, "rx_count='.replace(r'\t','\t'),'''	seq_printf(s, "cache_waits=%u cache_post=%u cache_injected=%u cache_rechecks=%u\\n",
		   trial.cache_waits, trial.cache_post, trial.cache_injected, trial.cache_rechecks);
	seq_printf(s, "rx_count=''')
drain=(src/'drain.inc').read_text().replace('cpu = fe_read(MDMA_RX_CPU);','cpu = ring_cpu(fe_read(MDMA_RX_CPU), cur);')
(dst/'drain.inc').write_text(drain)
(dst/'q10_qdma_flow.c').write_text(body)
p=dst/'replay.py'
p.write_text(p.read_text().replace("block('static bool same_engine','/* Called", "block('static u32 ring_cpu','/* Called").replace('int main(void){','''int main(void){
 init();R(PPE0_GLO_CFG)=0;trial.inject_sync=true;close_hardware();
 assert(trial.recovery_wait && trial.held_slots==3 && !trial.dirty && !flushes);
 retry_work(NULL);assert(trial.recovered && trial.cache_rechecks==1 && flushes==3);
 assert(trial.flows[0].retire_attempts==1);
 init();R(PPE0_GLO_CFG)=0;R(PPE0_CACHE)=3|BIT(8);close_hardware();
 assert(trial.recovery_wait && trial.cache_waits==1 && !trial.dirty && !flushes);
 R(PPE0_CACHE)=3;retry_work(NULL);assert(trial.recovered && flushes==3);
 init();R(PPE0_GLO_CFG)=0;trial.inject_sync=true;close_hardware();
 tbl[17092].ipv4_hnapt.info_blk1=0xa1000000; retry_work(NULL);
 assert(trial.dirty && !trial.recovered && tbl[17092].ipv4_hnapt.info_blk1==0xa1000000);
 puts("PASS transient barrier, cache command busy, replacement protected");
 init();trial.cold_ring=true;
 assert(ring_cpu(0xffff,0)==4199 && ring_cpu(0xffff,1)==65535);
 assert(ring_cpu(0,1)==0 && ring_cpu(0xffff,0)==65535);
 assert(ring_cpu(4200,0)==4200);
 init();R(PPE0_GLO_CFG)=0;trial.cold_ring=true;R(MDMA_RX_CPU)=65535;
 R(MDMA_RX_DMA)=0;trial.pending=false;close_hardware();
 assert(!trial.recovery_wait && releases==1);
 puts("PASS initial sentinel, idle stop, strict ongoing validation");
''').replace('#define read_poll_timeout(fn', '#define read_poll_timeout_atomic read_poll_timeout\n#define read_poll_timeout(fn'))
