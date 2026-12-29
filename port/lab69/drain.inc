/* A doorbell is irreversible. Stop new submissions under send_lock first.
 * Keep the owned BIND live while the last descriptor is in flight. Only the
 * worker polls here; no wait is added to the normal netdev egress path. */
static void drain_submission(void)
{
	struct uplink *f = &trial.flows[trial.fault_flow - 1];
	unsigned int head = trial.pending_head;
	unsigned int old = (head + TX_SLOTS - 1) % TX_SLOTS;
	struct qdma_desc *anchor = &trial.mem->tx[old];
	u32 v;

	if (trial.need_reclaim) {
		if (!read_poll_timeout(fe_read, v, v == tx_address(head),
				       20, 5000, false, QDMA_TX_DRX)) {
			dma_rmb();
			if (fe_read(QDMA_TX_DTX) == tx_address((head + 1) % TX_SLOTS) &&
			    (le32_to_cpu(READ_ONCE(anchor->word[2])) & DESC_CPU) &&
			    le32_to_cpu(READ_ONCE(anchor->word[1])) == tx_address(head)) {
				fe_write(QDMA_TX_CRX, tx_address(head));
				f->reclaimed++;
				trial.late_reclaim = true;
			}
		}
	}
	if (!read_poll_timeout(fe_read, v, v != trial.pending_mdma,
			       20, 5000, false, MDMA_RX_DMA)) {
		f->mdma_seen++;
		f->hw_bytes += trial.pending_bytes;
		trial.late_mdma = true;
	}
	trial.dtx = fe_read(QDMA_TX_DTX);
	trial.drx = fe_read(QDMA_TX_DRX);
	trial.drain_us = div_u64(ktime_get_ns() - trial.fault_ns, 1000);
}

/* After TX stops, require three consecutive intervals with PPE0 idle,
 * no DMA pointer change, and no new TX. Never touch PPE1 or reset PPE0. */
static bool pipeline_quiet(void)
{
	u32 last = fe_read(MDMA_RX_DMA);
	unsigned int i, quiet = 0;

	for (i = 0; i < 32; i++) {
		u32 cur;

		usleep_range(200, 350);
		cur = fe_read(MDMA_RX_DMA);
		trial.quiet_polls++;
		if (cur != last || (fe_read(PPE0_GLO_CFG) & PPE0_BUSY) ||
		    (fe_read(QDMA_CFG) & (QDMA_TX_BUSY | QDMA_TX_ENABLE)))
			quiet = 0;
		else if (++quiet == 3)
			return true;
		last = cur;
	}
	return false;
}
