/* A doorbell is irreversible. Stop new submissions under send_lock first.
 * Keep the owned BIND live while the last descriptor is in flight. Only the
 * worker polls here; no wait is added to the normal netdev egress path. */
static bool reclaim_pending(void)
{
	struct uplink *f = trial.flows[trial.fault_flow - 1];
	unsigned int head = trial.pending_head;
	unsigned int old = (head + TX_SLOTS - 1) % TX_SLOTS;
	struct qdma_desc *anchor = &trial.mem->tx[old];
	if (fe_read(QDMA_TX_DRX) != tx_address(head))
		return false;
	dma_rmb();
	if (fe_read(QDMA_TX_DTX) != tx_address((head + 1) % TX_SLOTS) ||
	    !(le32_to_cpu(READ_ONCE(anchor->word[2])) & DESC_CPU) ||
	    le32_to_cpu(READ_ONCE(anchor->word[1])) != tx_address(head))
		return false;
	fe_write(QDMA_TX_CRX, tx_address(head));
	f->reclaimed++;
	trial.need_reclaim = false;
	trial.late_reclaim = true;
	return true;
}

static void drain_submission(void)
{
	struct uplink *f = trial.flows[trial.fault_flow - 1];
	u32 v;

	if (trial.need_reclaim &&
	    !read_poll_timeout(fe_read, v, v == tx_address(trial.pending_head),
			       20, 5000, false, QDMA_TX_DRX))
		reclaim_pending();
	if (!read_poll_timeout(fe_read, v, v != trial.pending_mdma,
			       20, 5000, false, MDMA_RX_DMA) &&
	    v == (trial.pending_mdma + 1) % trial.rx_count && same_engine()) {
		account_mdma(f, trial.pending_bytes);
		trial.late_mdma = true;
		trial.late_us = div_u64(ktime_get_ns() - trial.fault_ns, 1000);
	}
	trial.dtx = fe_read(QDMA_TX_DTX);
	trial.drx = fe_read(QDMA_TX_DRX);
	trial.drain_us = div_u64(ktime_get_ns() - trial.fault_ns, 1000);
}

/* After TX stops, require three consecutive intervals with PPE0 idle,
 * no DMA pointer change, and no new TX. Never touch PPE1 or reset PPE0. */
static bool pipeline_quiet(void)
{
	unsigned int i, quiet = 0;

	for (i = 0; i < (trial.retry_count ? 5 : 32); i++) {
		u32 cur, cpu, busy, tx;

		usleep_range(200, 350);
		cur = fe_read(MDMA_RX_DMA);
		cpu = ring_cpu(fe_read(MDMA_RX_CPU), cur);
		busy = fe_read(PPE0_GLO_CFG) & PPE0_BUSY;
		tx = fe_read(QDMA_CFG) & (QDMA_TX_BUSY | QDMA_TX_ENABLE);
		trial.quiet_polls++;
		trial.ppe_busy_samples += !!busy;
		trial.tx_busy_samples += !!tx;
		trial.mdma_moves += cur != trial.last_dma;
		if (cpu >= trial.rx_count || cur >= trial.rx_count)
			trial.invalid_ring++;
		if (cur != trial.last_dma || busy || tx || cpu >= trial.rx_count ||
		    cur >= trial.rx_count || cpu == cur)
			quiet = 0;
		else if (++quiet == 3)
			return ktime_get_ns() - trial.close_ns >= (u64)trial.simulated_ms * NSEC_PER_MSEC;
		trial.last_dma = cur;
	}
	return false;
}
