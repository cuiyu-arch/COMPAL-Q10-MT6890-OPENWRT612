from pathlib import Path
import sys
src=Path(__file__).parent
d=Path(sys.argv[1])/'drivers/net/q10ppe'
assert (d/'orphan.inc').read_bytes()==(src/'orphan.inc').read_bytes()
def edit(name,*pairs):
    p=d/name
    s=p.read_text()
    for old,new in pairs:
        assert s.count(old)==1,(name,old)
        s=s.replace(old,new)
    p.write_text(s)
if 'lab=71 not_ready=' in (d/'q10-init.inc').read_text():
    assert (d/'grace.inc').read_bytes()==(src/'grace.inc').read_bytes()
    assert 'q71_extend(' in (d/'arbitrate.inc').read_text()
    sys.exit()
(d/'grace.inc').write_bytes((src/'grace.inc').read_bytes())
edit('arbitrate.inc',
 ('initial, advanced, usb_tcp;', 'initial, advanced, usb_tcp, extended;'),
 ('static bool q29_reserve(', '#include "grace.inc"\nstatic bool q29_reserve('),
 ('''		if (allow)
			atomic64_inc(&q32_wait_timeout);
		else
			atomic64_inc(&q32_wait_cancel);''','''		if (allow && s->generation == q48_generation) {
			atomic64_inc(&q32_wait_timeout);
			atomic64_inc(udp ? &q71_udp_timeout : &q71_tcp_timeout);
			if (s->extended) atomic64_inc(&q71_expired);
		} else {
			if (s->generation != q48_generation) atomic64_inc(&q71_generation);
			if (s->extended) atomic64_inc(&q71_cancelled);
			atomic64_inc(&q32_wait_cancel);
		}'''),
 ('	skip = q29_reserve(s, id, jiffies, allow, live, udp);','''	/* Do not change admission, ownership or the existing upload budget. */
	if (allow && !udp && s->stage == Q29_WAIT && time_after_eq(jiffies, s->expires))
		q71_extend(s, id, jiffies, allow, udp, th, off, len,
			   READ_ONCE(ct->proto.tcp.state) == TCP_CONNTRACK_ESTABLISHED);
	skip = q29_reserve(s, id, jiffies, allow, live, udp);'''))
edit('egress.inc',('if (slot->retried) atomic64_inc(&q33_rebound);',
                   'if (slot->extended) atomic64_inc(&q71_bound);\n\t\t\tif (slot->retried) atomic64_inc(&q33_rebound);'))
edit('q10-init.inc',('lab=70 not_ready=', 'lab=71 not_ready='),
 ('static ssize_t q33_write(','''static ssize_t q71_write(struct file *file, const char __user *buf, size_t len, loff_t *off)
{
	char v[2];

	if (!capable(CAP_NET_ADMIN) || !capable(CAP_SYS_ADMIN)) return -EPERM;
	if (!len || len > sizeof(v)) return -EINVAL;
	if (copy_from_user(v, buf, len)) return -EFAULT;
	if (v[0] < '0' || v[0] > '6' || (len == 2 && v[1] != '\\n')) return -EINVAL;
	WRITE_ONCE(q71_grace, v[0] - '0');
	return len;
}
static const struct proc_ops q71_ops = { .proc_write = q71_write };
static ssize_t q33_write('''),
 ('\tseq_printf(s, "wait_timeout=',r'''	seq_printf(s, "tcp_grace=%u wait_extended=%lld wait_bound=%lld wait_expired=%lld wait_aborted=%lld\n",
		   READ_ONCE(q71_grace), atomic64_read(&q71_extended), atomic64_read(&q71_bound),
		   atomic64_read(&q71_expired), atomic64_read(&q71_cancelled));
	seq_printf(s, "tcp_timeout=%lld udp_timeout=%lld wait_generation=%lld\n",
		   atomic64_read(&q71_tcp_timeout), atomic64_read(&q71_udp_timeout), atomic64_read(&q71_generation));
	seq_printf(s, "wait_timeout='''),
 ('\tproc_create("q10_ppe_profile"', '\tproc_create("q10_ppe_tcp_grace", 0200, NULL, &q71_ops);\n\tproc_create("q10_ppe_profile"'))
