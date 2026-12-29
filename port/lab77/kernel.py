"""Reapply only the audited Lab76 -> Lab77 edits. Fail on base drift."""
from pathlib import Path
import sys, hashlib

k = Path(sys.argv[1])
ppe = k/'drivers/net/q10ppe'
rx = k/'drivers/misc/mediatek/eccci/hif'
def once(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)

def change(path, digest, transform):
    base = path.with_suffix(path.suffix+'.lab76-base')
    if not base.exists():
        assert hashlib.sha256(path.read_bytes()).hexdigest() == digest, path
        base.write_bytes(path.read_bytes())
    assert hashlib.sha256(base.read_bytes()).hexdigest() == digest
    data = transform(base.read_text())
    if data != path.read_text():
        path.write_text(data)

def med(s):
    start = s.index('static int dpmaif_alloc_med_rx_buf(')
    end = s.index('static int dpmaif_send_med_skb_to_net(',start)
    block = s[start:end]
    block = once(block, '__dev_alloc_skb(bat_req->pkt_buf_sz,\n\t\t\t(blocking ? GFP_KERNEL : GFP_ATOMIC))',
                 'q77_new_head(bat_req->pkt_buf_sz, blocking)')
    block = once(block, 'netdev_alloc_frag(size);/* napi_alloc_frag(size) */','q77_new_frag(size);')
    # DMA error owns exactly one reference, and no slot was published.
    assert block.count('ccci_free_skb(new_skb);') == 2
    block = block.replace('ccci_free_skb(new_skb);','atomic64_inc(&q77_head.map_fail);',1)
    block = once(block,'ccci_free_skb(new_skb);','dev_kfree_skb_any(new_skb);')
    block = once(block,'put_page(virt_to_head_page(data));',
                 'atomic64_inc(&q77_frag.map_fail);\n\t\t\tput_page(page);')
    block = once(block,'cur_skb->data_len = skb_data_size(new_skb);',
                 '''cur_skb->data_len = skb_data_size(new_skb);
		WRITE_ONCE(q77_heads[cur_bat_idx], new_skb->head_frag ?
			   q77_page_tag(virt_to_head_page(new_skb->head)) : 1);''')
    block = once(block,'cur_page->data_len = bat_req->pkt_buf_sz;',
                 'cur_page->data_len = bat_req->pkt_buf_sz;\n\t\tWRITE_ONCE(q77_frags[cur_bat_idx], q77_page_tag(page));')
    s = s[:start]+'#include "q77-rx.inc"\n\n'+block+s[end:]
    s = once(s, 'END:\n\tcur_skb->skb = NULL;\n\tret = dpmaif_alloc_med_rx_buf',
             'END:\n\tcur_skb->skb = NULL;\n\tWRITE_ONCE(q77_heads[skb_idx], 0);\n\tret = dpmaif_alloc_med_rx_buf')
    s = once(s,'\n\tret = dpmaif_alloc_med_rx_frag(bat_req, rxq->index, 1,',
             '\n\tWRITE_ONCE(q77_frags[pageId], 0);\n\tret = dpmaif_alloc_med_rx_frag(bat_req, rxq->index, 1,')
    a = s.index('static int dpmaif_stop_rxq(')
    b = s.index('memset(rxq->pit_base',a)
    s = s[:b]+'''/* Drop cache bias only. In-flight skbs keep their own references. */
	q77_drain(&q77_head);
	q77_drain(&q77_frag);
	for (j = 0; j < DPMAIF_DL_BAT_ENTRY_SIZE; j++) {
		WRITE_ONCE(q77_heads[j], 0);
		WRITE_ONCE(q77_frags[j], 0);
	}
	'''+s[b:]
    start = s.index('static int __init ccci_hif_dpmaif_init(void)')
    return s[:start]+once(s[start:],'\n#else\n\tCCCI_ERROR_LOG(-1, TAG, "dpmaif not support',
                '\n\tif (!proc_create_single("q10_rx_mem", 0400, NULL, q77_show))\n\t\tpr_warn("Q10 RX counters unavailable\\n");\n#else\n\tCCCI_ERROR_LOG(-1, TAG, "dpmaif not support')

def tail(s):
    # q35_retire rejects v6 and q51_retire6 requires it. q30_bind always
    # zero-initializes the complete owner record before publishing the family.
    a=s.index('struct q28_recent {')
    b=s.index('static struct q28_recent q28_slots',a)
    s=s[:a]+'''struct q28_recent {
	unsigned long expires, drain_until;
	u32 channel, cookie, path, serial, seq, data_bytes, ports;
	u16 key, budget;
	bool valid, owner, seq_valid, closed, drain_valid, early6, v6, udp;
	/* Discard-only identity, selected by v6. Never used for delivery. */
	union {
		struct { u32 src, dst, wan, wan_port; };
		u32 addr6[8];
	};
};
static_assert(FOE_4TB_SIZ <= 65536 && sizeof(struct q28_recent) == 88);
'''+s[b:]
    return once(s,'#define Q30_TAIL_MAX 512','#define Q30_TAIL_MAX 512\nstatic_assert(Q30_TAIL_MAX <= 65535);')

def usb(s):
    # This is a software-only PPE peer record, not a hardware descriptor.
    return once(s,'''	u32 serial, cookie, path;
	unsigned long until;''','''	unsigned long until;
	u32 serial, cookie, path;''').replace('static struct q51_usb q51_usb[','static_assert(sizeof(struct q51_usb) == 80);\nstatic struct q51_usb q51_usb[')

assert 'q->handle == 0x74020000' in (k/'net/netfilter/nf_flow_table_ip.c').read_text()
(rx/'q77-rx.inc').write_bytes(Path(__file__).with_name('rx.inc').read_bytes())
change(rx/'ccci_hif_dpmaif.c','3d2626e979b69f49a382bd5d2c9027ce5ca9053a8afbcb515aada97bebecdaaa',med)
change(ppe/'tail.inc','d3639e9497a8b310be5f14920fd32bba3cbeff9804e012901787ceebcf21ef7a',tail)
change(ppe/'usb.inc','6123a53ac4caa42d676a72f1ce6d5e039edfcb7a6211d178d2c440562f95ed71',usb)
change(ppe/'q10-init.inc','447da7c5bb060c1660c2d46fe7fbb7e872ecd268f25d0fd437073747a8e22500',
       lambda s: once(s,'lab=76 not_ready=', 'lab=77 not_ready='))

def ccci(s):
    a=s.index('static void dump_retrieve_info(void)')
    b=s.index('static int __init collect_lk_boot_arguments(void)',a)
    s=s[:a]+'#include "q77-retrieve.inc"\n\n'+s[b:]
    s=once(s, '\tdump_retrieve_info();\n', '')
    s=once(s, '\tverify_md_enable_setting();', '\tverify_md_enable_setting();\n\tq77_retrieve(node);')
    s=once(s, '\tfind_ccci_tag_inf("hdr_tbl_inf", (char *)md_inf, sizeof(md_inf));',
           '''	if (md_num < 1 || md_num > ARRAY_SIZE(md_inf) ||
	    find_ccci_tag_inf("hdr_tbl_inf", (char *)md_inf, sizeof(md_inf)) <
	    md_num * (int)sizeof(*md_inf)) {
		s_g_lk_load_img_status |= LK_LOAD_MD_ERR_LK_INFO_FAIL;
		return;
	}''')
    return once(s,'if ((md_id < MAX_MD_NUM_AT_LK)\n\t\t\t\t&& (md_resv_mem_size',
                'if ((unsigned int)md_id < MAX_MD_NUM_AT_LK\n\t\t\t\t&& (md_resv_mem_size')
util=k/'drivers/misc/mediatek/ccci_util'
(util/'q77-retrieve.inc').write_bytes(Path(__file__).with_name('retrieve.inc').read_bytes())
change(util/'ccci_util_lib_fo.c','37878a35646395bf266ca2989c92116eaa2e44b8dffda935d1aa847dbb54db4d',ccci)
