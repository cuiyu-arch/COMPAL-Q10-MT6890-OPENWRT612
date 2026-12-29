"""Backpressure on AP queues only. Keep station and firmware settings intact."""
from pathlib import Path
import sys
def patch(name,old,new,n=1):
 p=Path(sys.argv[1])/'mlinux'/name
 s=p.read_text()
 assert s.count(old)==n,(name,old)
 p.write_text(s.replace(old,new))
patch('moal_main.c','static void woal_set_interface_pending_limits(', """MODULE_INFO(q10_ap_watermarks, "192/96");
static void woal_set_interface_pending_limits(""")
patch('moal_main.c','priv->low_tx_pending = MCLIENT_LOW_TX_PENDING;\n\t}',"""priv->low_tx_pending = MCLIENT_LOW_TX_PENDING;
	}
	/* Stop before thousands of packets enter firmware. Leave airtime
	 * for other access categories and use the normal completion wake. */
	if (priv->bss_type == MLAN_BSS_TYPE_UAP) {
		priv->max_tx_pending = 192;
		priv->low_tx_pending = 96;
	}""")
patch('moal_main.c','dev->tx_queue_len = MCLIENT_MAX_TX_PENDING;',"""dev->tx_queue_len = MCLIENT_MAX_TX_PENDING;
	if (priv->bss_type == MLAN_BSS_TYPE_UAP)
		dev->tx_queue_len = 256;""")
# A completion can cross the wake threshold just before stop. Recheck after
# publishing XOFF to prevent losing the wakeup on a concurrent completion.
patch('moal_main.c','netif_tx_stop_queue(txq);\n\t\t\tmoal_tp_accounting_rx_param',"""netif_tx_stop_queue(txq);
			if (priv->bss_type == MLAN_BSS_TYPE_UAP) {
				smp_mb();
				if (atomic_read(&priv->wmm_tx_pending[index]) <=
				    priv->low_tx_pending && netif_carrier_ok(priv->netdev) &&
				    netif_running(priv->netdev))
					netif_tx_wake_queue(txq);
			}
			moal_tp_accounting_rx_param""",2)
patch('moal_debug.c','seq_printf(sfp, "wmm_tx_pending[%d]:%d', 'seq_printf(sfp, "wmm_tx_pending[%d]:%d')
