"""Build a disposable TCP experiment around Lab63's tested QDMA ring."""
import sys
from pathlib import Path


src = Path(__file__).resolve().parent
text = (src.parent / 'lab63/q10_qdma_trial.c').read_text(encoding='utf-8')


def replace(old, new):
    global text
    if text.count(old) != 1:
        raise ValueError(f'Unexpected Lab63 source near {old[:80]!r}')
    text = text.replace(old, new)


replace('#include <linux/completion.h>\n', '')
replace('#include <net/udp.h>', '#include <net/tcp.h>')
replace('0x01010101', '0xdf050505')
replace('static DECLARE_COMPLETION(dns_reply);\n', '')
replace('u32 tx_done, release_done, owner;', '''u32 tx_done, release_done, owner;
	bool hw_reply, fallback;
	u32 captured, suppressed, software;''')
start = text.index('static unsigned int watch_reply(')
stop = text.index('static u32 trial_key(void)', start)
text = text[:start] + (src / 'tcp-flow.inc').read_text(encoding='utf-8') + '\n' + text[stop:]
replace('a->bfib1.udp = 1;', 'a->bfib1.udp = 0;')
replace('static int qdma_send_one(u8 channel)', 'static int qdma_send_one(u8 channel, bool force_fallback)')
replace('SOCK_DGRAM, IPPROTO_UDP', 'SOCK_STREAM, IPPROTO_TCP')
replace('err = kernel_connect(sock,', '''WRITE_ONCE(sock->sk->sk_sndtimeo, msecs_to_jiffies(1800));
	err = kernel_connect(sock,''')
replace('\tlength = make_frame(mem->frame);\n', '')
replace('''	reinit_completion(&dns_reply);
	err = nf_register_net_hook(&init_net, &reply_hook);
	if (err)
		goto put;
''', '''	memset(&tcp_trial, 0, sizeof(tcp_trial));
	tcp_trial.sk = sock->sk;
	tcp_trial.hold = true;
	err = nf_register_net_hook(&init_net, &tcp_hook);
	if (err)
		goto put;
	err = queue_dns_query(sock);
	if (err < 0)
		goto unhook;
	err = read_poll_timeout(READ_ONCE, value, value, 1000, 100000, false, tcp_trial.length);
	if (err)
		goto unhook;
	length = make_tcp_frame(mem->frame);
	if (!length || force_fallback) {
		err = -EAGAIN;
		goto unhook;
	}
''')
replace('result.returned = !!wait_for_completion_timeout(&dns_reply, msecs_to_jiffies(1200));',
        'result.hw_reply = result.returned = tcp_dns_reply(sock, 750);')
replace('''unhook:
	nf_unregister_net_hook(&init_net, &reply_hook);
''', '''unhook:
	spin_lock_bh(&tcp_trial_lock);
	tcp_trial.hold = false;
	spin_unlock_bh(&tcp_trial_lock);
	if (!result.returned && READ_ONCE(tcp_trial.length)) {
		result.fallback = true;
		result.returned = tcp_dns_reply(sock, 2800);
	}
	nf_unregister_net_hook(&init_net, &tcp_hook);
	result.captured = tcp_trial.length;
	result.suppressed = tcp_trial.suppressed;
	result.software = tcp_trial.software;
	if (force_fallback && result.fallback && result.returned && result.software && !result.submitted)
		err = 0;
''')
replace('''	seq_printf(s, "mib_valid=''','''	seq_printf(s, "tcp_captured=%u tcp_hw_reply=%u tcp_fallback=%u tcp_held_retries=%u tcp_sw_segments=%u\\n",
		   result.captured, result.hw_reply, result.fallback, result.suppressed, result.software);
	seq_printf(s, "mib_valid=''')
replace('''	u8 channel;
	int rc;''','''	u8 cmd;
	int rc;''')
replace('''if (count != 1 || copy_from_user(&channel, data, 1) || (channel != '2' && channel != '3'))''',
        '''if (count != 1 || copy_from_user(&cmd, data, 1) || (cmd != '2' && cmd != '3' && cmd != 'f'))''')
replace("rc = qdma_send_one(channel - '0');", "rc = qdma_send_one(cmd == 'f' ? 2 : cmd - '0', cmd == 'f');")
replace('COMPAL Q10 QDMA TX trial', 'COMPAL Q10 isolated TCP QDMA experiment')

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
(out / 'q10_qdma_trial.c').write_text(text, encoding='utf-8', newline='\n')
(out / 'Makefile').write_text('''obj-m := q10_qdma_trial.o
ccflags-y += -I$(srctree)/drivers/net/q10ppe
ccflags-y += -DCONFIG_ARCH_COLGIN -DCONFIG_RA_HW_NAT_TBL_32K -DCONFIG_RA_HW_NAT_HASH1
''', encoding='ascii', newline='\n')
