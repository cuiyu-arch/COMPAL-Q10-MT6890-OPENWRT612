from pathlib import Path
import sys
k=Path(sys.argv[1])
def once(path,old,new):
 p=k/path
 text=p.read_text()
 if new in text:return
 assert text.count(old)==1,(path,old)
 p.write_text(text.replace(old,new))
once('net/bridge/br_device.c','#include "br_private.h"','#include "br_private.h"\n#include <linux/device.h>')
once('net/bridge/br_device.c',' if (!strcmp(p->dev->name, "usb0")) return 1;',""" if (!strcmp(p->dev->name, "usb0")) return 1;
 /* Only USB Ethernet devices enslaved to this bridge. Resolve the
  * actual driver, not an ethN name which can belong to another port. */
 if (p->dev->dev.parent && p->dev->dev.parent->bus && !strcmp(p->dev->dev.parent->bus->name, "usb")) {
  const struct device_driver *driver = READ_ONCE(p->dev->dev.parent->driver);
  if (driver && !strcmp(driver->name, "r8152")) return 3;
 }""")
once('drivers/net/q10ppe/Makefile','-DCONFIG_EDMA_RX','-DCONFIG_EDMA_RX -DCONFIG_RA_HW_NAT_IPV6')
once('drivers/net/q10ppe/hnat_common.c',"""			ppe_flow_set |=
			    (BIT_IPV4_DSL_EN | BIT_IPV6_6RD_EN | BIT_IPV6_3T_ROUTE_EN |
			     BIT_IPV6_5T_ROUTE_EN);
			/* ppe_flow_set |= (BIT_IPV6_HASH_FLAB); // flow label */
			ppe_flow_set |= (BIT_IPV6_HASH_GREK);
			ppe_flow_set |= (BIT_IPV4_464XLAT_EN);""","""			/* Native routed IPv6 with TCP/UDP ports only. */
			ppe_flow_set |= BIT_IPV6_5T_ROUTE_EN;""")

# Admission only. EDMA traffic for an existing owner must still drain.
br='net/bridge/br_device.c'
once(br,'int q10_lan_peer(struct net_device *, const unsigned char *);',
        'int q10_lan_peer(struct net_device *, const unsigned char *, bool);')
once(br,'int q10_lan_peer(struct net_device *dev, const unsigned char *addr)',
        'int q10_lan_peer(struct net_device *dev, const unsigned char *addr, bool admission)')
once(br,' if (!strcmp(p->dev->name, "uap0") || !strcmp(p->dev->name, "muap0")) return 2;',""" if (!strcmp(p->dev->name, "uap0") || !strcmp(p->dev->name, "muap0")) {
  if (admission) {
   unsigned int i, n = READ_ONCE(p->dev->real_num_tx_queues);

   for (i = 0; i < n; i++)
    if (netif_xmit_stopped(netdev_get_tx_queue(p->dev, i)))
     return -EAGAIN;
  }
  return 2;
 }""")

# This is the fixed host address provisioned by q10-usb-config for all
# gadget modes. Only suppress locally routed unknown *unicast* to that
# exact host on the Q10 LAN. Do not modify broadcast, multicast, FDB hits,
# normal unknown destinations, or a connected USB peer.
once(br,'int q10_lan_peer(struct net_device *, const unsigned char *, bool);',
     """atomic64_t q52_usb_flood = ATOMIC64_INIT(0);
static bool q52_absent_usb(struct net_device *br, const unsigned char *dest)
{
 static const u8 host[ETH_ALEN] = { 2, 0x68, 0x90, 0x10, 0, 2 };
 struct net_device *u;

 if (!ether_addr_equal(dest, host) || strcmp(br->name, "br-lan") ||
     dev_net(br) != &init_net) return false;
 u = dev_get_by_name_rcu(&init_net, "usb0");
 return !u || !netif_running(u) || !netif_carrier_ok(u) ||
        netdev_master_upper_dev_get_rcu(u) != br;
}
int q10_lan_peer(struct net_device *, const unsigned char *, bool);""")
once(br,'		br_flood(br, skb, BR_PKT_UNICAST, false, true, vid);',"""#if IS_ENABLED(CONFIG_HW_NAT)
		if (unlikely(q52_absent_usb(dev, dest))) {
			atomic64_inc(&q52_usb_flood);
			kfree_skb(skb);
			goto out;
		}
#endif
		br_flood(br, skb, BR_PKT_UNICAST, false, true, vid);""")

# Observe the real TX queue and CCCI data channel. Never consume the skb.
once('drivers/misc/mediatek/eccci/hif/ccci_hif_dpmaif.c',
     'ccci_h = *(struct ccci_header *)skb->data;\n\tskb_pull(skb, sizeof(struct ccci_header));',
     """ccci_h = *(struct ccci_header *)skb->data;
	skb_pull(skb, sizeof(struct ccci_header));
	{
		extern void q54_dpmaif(const struct sk_buff *, u32, u32, bool);
		q54_dpmaif(skb, ccci_h.data[0], txq->index,
			     remain_cnt < txq->drb_size_cnt / 8);
	}""")
