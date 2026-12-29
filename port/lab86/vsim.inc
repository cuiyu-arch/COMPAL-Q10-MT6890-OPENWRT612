/* SPDX-License-Identifier: GPL-2.0-only */
/* MT6330 LDO_VSIM1_MON, DA_VSIM1_B_EN[0] and DA_VSIM1_B_STB[1].
 * One read takes both indications at the same instant. These bits do not
 * measure socket voltage. Reuse the chip-verified device and its bus lock. */
static ssize_t sim1_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct q10_rf *rf = dev_get_drvdata(dev);
	u8 mon;
	int rc;

	mutex_lock(&rf->lock);
	rc = rf_read(rf, 0x1c0a, &mon);
	mutex_unlock(&rf->lock);
	if (rc)
		return rc < 0 ? rc : -EIO;
	return sysfs_emit(buf, "en=%u stb=%u\n", mon & 1U, (mon >> 1) & 1U);
}
static DEVICE_ATTR_RO(sim1);
