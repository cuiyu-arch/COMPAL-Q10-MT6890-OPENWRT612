/* A posted descriptor cannot be retried as a new packet. A few immediate
 * observations avoid a busy delay on short completions. Keep the original
 * slow polls, ordered MMIO reads and all DMA/ownership checks. */
static inline int quick_qdma(u32 expected)
{
	u32 v;
	int i;

	for (i = 0; i < 3; i++) {
		if (fe_read(QDMA_TX_DRX) == expected) {
			trial.q_short++;
			return 0;
		}
	}
	trial.q_slow++;
	return read_poll_timeout_atomic(fe_read, v, v == expected, 1, 200, false, QDMA_TX_DRX);
}

static inline int quick_mdma(u32 previous, u32 *seen)
{
	int i;

	for (i = 0; i < 2; i++) {
		*seen = fe_read(MDMA_RX_DMA);
		if (*seen != previous) {
			trial.m_short++;
			return 0;
		}
	}
	trial.m_slow++;
	return read_poll_timeout_atomic(fe_read, *seen, *seen != previous, 1, 120, false, MDMA_RX_DMA);
}
