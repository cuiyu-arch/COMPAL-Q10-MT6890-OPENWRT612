"""Remove the four-entry admission ceiling. One independent owner per PPE0 hash bucket."""
from pathlib import Path
import sys
d=Path(sys.argv[1])
p=d/'q10_qdma_flow.c'
src=p.read_text()
def rep(a,b):
    global src
    assert src.count(a)==1,(a,src.count(a))
    src=src.replace(a,b)
rep('MODULE_VERSION("72.5")','MODULE_VERSION("72.6")')
rep('#define MAX_FLOWS 4\n#define CANDIDATE_BITS 3', '''/* hash_key() selects one of 8192 four-way hardware buckets. This driver
 * publishes only the first key, never probes a foreign way. The legacy
 * manually specified test uses a small, separate on-stack argument list. */
#define MAX_FLOWS 8192
#define MANUAL_SPECS 4
#define REPORT_FLOWS 16
#define CANDIDATE_BITS 8''')
rep('struct uplink {','struct uplink {\n\tu32 index;')
rep('struct uplink flows[MAX_FLOWS];','''struct uplink *flows[MAX_FLOWS];
	struct uplink initial[MANUAL_SPECS];
	u16 owner[MAX_FLOWS];
	unsigned long reusable[BITS_TO_LONGS(MAX_FLOWS)];
	u32 live_bindings, peak_bindings, alloc_miss, collisions;''')
rep('static u32 fe_read(unsigned int offset)',r'''/* Always under control with the net hook gone and the timer drained. */
static void release_owners(void)
{
	unsigned int i;

	for (i = MANUAL_SPECS; i < trial.count; i++)
		kfree(trial.flows[i]);
}

static u32 fe_read(unsigned int offset)''')
rep('''	memset(&trial, 0, sizeof(trial));''','''	release_owners();
	memset(&trial, 0, sizeof(trial));
	for (i = 0; i < MANUAL_SPECS; i++) {
		trial.flows[i] = &trial.initial[i];
		trial.initial[i].index = i;
	}''')
rep('cancel_delayed_work_sync(&cleanup_retry);','cancel_delayed_work_sync(&cleanup_retry);\n\trelease_owners();')
rep('struct flow_spec spec[MAX_FLOWS]', 'struct flow_spec spec[MANUAL_SPECS]')
rep('char *args[3 + 4 * MAX_FLOWS]', 'char *args[3 + 4 * MANUAL_SPECS]')
rep('''	for (i = 0; i < trial.count; i++)
		if (trial.flows[i].published && trial.flows[i].key == key)
			return false;''','''	if (trial.automatic) {
		if (trial.owner[key >> 2] != f->index + 1)
			return false;
	} else {
		for (i = 0; i < trial.count; i++)
			if (trial.flows[i]->published && trial.flows[i]->key == key)
				return false;
	}''')
rep('f->published = true;', '''f->published = true;
	trial.live_bindings++;
	if (trial.live_bindings > trial.peak_bindings)
		trial.peak_bindings = trial.live_bindings;''')
rep('f->slot_retired = true;', '''f->slot_retired = true;
			spin_lock_bh(&send_lock);
			if (trial.live_bindings)
				trial.live_bindings--;
			spin_unlock_bh(&send_lock);''')
rep('''	for (i = 0; i < trial.count; i++)
		if (!trial.flows[i].disabled)''','''	if (trial.automatic) {
		schedule_work(&retire);
		return;
	}
	for (i = 0; i < trial.count; i++)
		if (!trial.flows[i]->disabled)''')
rep('''	for (i = 0; i < trial.count; i++) {
		f = &trial.flows[i];''','''	/* Automatic flows have their translated tuple before publication.
	 * Check the candidate directly, then still verify conntrack identity. */
	if (trial.automatic) {
		u16 id = trial.owner[hash_key(ip, th) >> 2];

		i = id ? id - 1 : trial.count;
	} else {
		i = 0;
	}
	for (; i < trial.count; i = trial.automatic ? trial.count : i + 1) {
		f = trial.flows[i];''')
rep('''		if (f->disabled && !f->published)
			f->reusable = true;''','''		if (f->disabled && !f->published) {
			f->reusable = true;
			__set_bit(i, trial.reusable);
		}''')
rep('''			f->reusable = f->slot_retired;''','''			f->reusable = f->slot_retired;
			if (f->reusable)
				__set_bit(i, trial.reusable);''')
rep('''		struct uplink *f = &trial.flows[i];
		bool ready;''','''		struct uplink *f;
		bool ready;''')
rep('''		ready = f->disabled && f->slot;''','''		f = trial.flows[i];
		ready = f->disabled && f->slot;''')
rep('''				struct uplink *f = &trial.flows[i];

				if (f->disabled)''','''				struct uplink *f;

				if (i && !(i & 15)) {
					spin_unlock_bh(&send_lock);
					cond_resched();
					spin_lock_bh(&send_lock);
					if (!trial.enabled)
						break;
				}
				f = trial.flows[i];
				if (f->disabled)''')
rep('''	for (i = 0; i < trial.count; i++) {
		struct uplink *f = &trial.flows[i];

		seq_printf(s, "flow=''',r'''	seq_printf(s, "hash_buckets=%u live_bindings=%u peak_bindings=%u alloc_miss=%u collisions=%u detail_limit=%u\n",
		   MAX_FLOWS, trial.live_bindings, trial.peak_bindings, trial.alloc_miss, trial.collisions, REPORT_FLOWS);
	for (i = 0; i < trial.count; i++) {
		struct uplink *f;

		if (i == REPORT_FLOWS) {
			if (trial.fault_flow <= REPORT_FLOWS)
				break;
			i = trial.fault_flow - 1;
		} else if (i > REPORT_FLOWS) {
			break;
		}
		f = trial.flows[i];
		seq_printf(s, "flow=''')
rep('trial.inflight_idx = f - trial.flows;', 'trial.inflight_idx = f->index;')
rep('trial.simulate = f == trial.flows &&','trial.simulate = !f->index &&')
rep('trial.fault_flow = (f - trial.flows) + 1;', 'trial.fault_flow = f->index + 1;')
rep('&trial.flows[i].original','&trial.flows[i]->original')
src=src.replace('&trial.flows[','trial.flows[').replace('tuple *t = trial.flows[i]->original','tuple *t = &trial.flows[i]->original')
p.write_text(src)
p=d/'drain.inc'
p.write_text(p.read_text().replace('&trial.flows[','trial.flows['))
p=d/'select.inc'
s=p.read_text().replace('our four original tuples','our original tuples')
s=s.replace('struct uplink *f = NULL;', 'struct uplink *f;\n\tu32 bucket = hash_key(ip, th) >> 2;')
a=s.index('\tfor (i = 0; i < trial.count; i++)')
b=s.index('\t{\n\t\tstruct uplink fresh',a)
s=s[:a]+'''	if (trial.owner[bucket]) {
		i = trial.owner[bucket] - 1;
		f = trial.flows[i];
		if (!f->reusable) {
			trial.collisions++;
			goto out;
		}
		if (nf_ct_tuple_equal(&f->original, &ct->tuplehash[IP_CT_DIR_ORIGINAL].tuple) &&
		    f->cookie == nf_ct_get_id(ct) && strcmp(f->disabled, "idle"))
			goto out;
	} else {
		i = find_first_bit(trial.reusable, trial.count);
	}
	c = admit(ct, th, payload, i < MAX_FLOWS);
	if (!c || i >= MAX_FLOWS)
		goto out;
	f = trial.flows[i];
'''+s[b:]
a=s.index('\t\tc->packets = 0;')
b=s.index('\t\t\ttrial.old_tx',a)
s=s[:a]+'''		if (!f) {
			if (i != trial.count)
				goto out;
			f = kzalloc(sizeof(*f), GFP_ATOMIC | __GFP_NOWARN);
			if (!f) {
				trial.alloc_miss++;
				goto out;
			}
			trial.flows[i] = f;
		}
		c->packets = 0;
		if (i == trial.count) {
			trial.count++;
		} else {
			if (!f->reusable || f->slot)
				goto out;
			if (trial.owner[f->key >> 2] == i + 1)
				trial.owner[f->key >> 2] = 0;
			__clear_bit(i, trial.reusable);
'''+s[b:]
s=s.replace('\t\t*f = fresh;', '''		fresh.index = i;
		fresh.key = bucket << 2;
		*f = fresh;
		trial.owner[bucket] = i + 1;''')
p.write_text(s)
p=d/'replay.py'
s=p.read_text().replace("block('static struct flow_trial {','static u32 fe_read')","block('static struct flow_trial {','/* Always under control')")
s=s.replace('#define ETH_HLEN 14','#define ETH_HLEN 14\n#define BITS_TO_LONGS(n) ((n)/64)').replace('typedef uint8_t u8;','typedef uint8_t u8;\ntypedef uint16_t u16;')
s=s.replace('trial.mem=&mem;','for(int i=0;i<3;i++) trial.flows[i]=&trial.initial[i];\n trial.mem=&mem;').replace('&trial.flows[','trial.flows[').replace('trial.flows[i].','trial.flows[i]->').replace('trial.flows[0].','trial.flows[0]->')
p.write_text(s)
