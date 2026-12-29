"""Keep Lab73 PPE bindings intact. Shape packets after EDMA delivery."""
from pathlib import Path
import sys

ppe = Path(sys.argv[1]) / 'drivers/net/q10ppe'
for name, old, new in (
    ('q10-init.inc', 'lab=73 not_ready=', 'lab=74 not_ready='),
    ('hnat_common.c', 'pr_info("%s, FOE_AI(skb):0x%x, FOE_SP(skb):%d, pse_port:',
                      'pr_debug("%s, FOE_AI(skb):0x%x, FOE_SP(skb):%d, pse_port:'),
):
    path = ppe / name
    source = path.read_text()
    if source.count(new) == 1 and old not in source:
        continue
    assert source.count(old) == 1 and new not in source, name
    path.write_text(source.replace(old, new))

# Even with fw4 *hardware* offload disabled, a software flowtable entry can
# cache the physical bridge port (FLOW_OFFLOAD_XMIT_DIRECT). Consult the
# current root at transmit time so existing IPv4 and IPv6 flows also switch
# immediately. Limit this to ordinary routed traffic on the Q10 LAN bridge.
path = Path(sys.argv[1]) / 'net/netfilter/nf_flow_table_ip.c'
source = path.read_text()
marker = '/* Q10 Lab74: keep direct cellular replies inside the LAN shaper. */'
if marker not in source:
    point = '\tskb->dev = outdev;\n\tdev_hard_header(skb, skb->dev, type,'
    assert source.count(point) == 1
    source = source.replace('#include <net/gso.h>', '''#include <net/gso.h>
#include <net/sch_generic.h>
#include <linux/etherdevice.h>
#include <linux/if_bridge.h>''')
    path.write_text(source.replace(point, r'''	/* Q10 Lab74: keep direct cellular replies inside the LAN shaper. */
	if (netif_is_bridge_port(outdev) &&
	    (!strcmp(skb->dev->name, "ccmni2") || !strcmp(skb->dev->name, "ccmni3"))) {
		struct net_device *br = netdev_master_upper_dev_get_rcu(outdev);

		if (br && netif_is_bridge_master(br) && !strcmp(br->name, "br-lan") &&
		    !br_vlan_enabled(br) && !skb_vlan_tag_present(skb) &&
		    ether_addr_equal(br->dev_addr, tuplehash->tuple.out.h_source)) {
			const struct Qdisc *q = rcu_dereference(br->qdisc);

			if (q && q->handle == 0x74020000 && !strcmp(q->ops->id, "cake"))
				outdev = br;
		}
	}

''' + point))
