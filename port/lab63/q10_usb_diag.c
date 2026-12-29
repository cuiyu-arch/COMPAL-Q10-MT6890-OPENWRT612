// SPDX-License-Identifier: GPL-2.0-only
#include <linux/device.h>
#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>

static struct proc_dir_entry *usb_cc_proc;

static int cc_show(struct seq_file *s, void *unused)
{
	struct device *dev = bus_find_device_by_name(&i2c_bus_type, NULL, "4-0047");
	struct i2c_client *client;
	int before, after, accessory, settings, kind;
	static const char *const accessory_names[] = {
		"none", "reserved", "reserved", "reserved",
		"audio", "audio-charge-through", "debug", "reserved",
	};

	if (!dev) {
		seq_puts(s, "status=missing\n");
		return 0;
	}
	client = i2c_verify_client(dev);
	if (!client || strcmp(client->name, "q10-sgm7220") || !device_is_bound(dev)) {
		seq_puts(s, "status=unbound\n");
		goto out;
	}
	before = i2c_smbus_read_byte_data(client, 9);
	accessory = i2c_smbus_read_byte_data(client, 8);
	settings = i2c_smbus_read_byte_data(client, 10);
	after = i2c_smbus_read_byte_data(client, 9);
	if (before < 0 || accessory < 0 || settings < 0 || after < 0) {
		seq_printf(s, "status=i2c-error reg09_first=%d reg08=%d reg0a=%d reg09_last=%d\n",
			   before, accessory, settings, after);
		goto out;
	}
	kind = (accessory >> 1) & 7;
	seq_printf(s, "status=%s reg08=0x%02x reg09_first=0x%02x reg0a=0x%02x reg09_last=0x%02x\n",
		   ((before ^ after) & 0xe0) ? "changing" : "sampled",
		   accessory, before, settings, after);
	seq_printf(s, "attached=%d cc=%d accessory_code=%d accessory=%s active_cable=%d mode_select=%d\n",
		   after >> 6, ((after >> 5) & 1) + 1, kind, accessory_names[kind],
		   accessory & 1, (settings >> 4) & 3);
out:
	put_device(dev);
	return 0;
}

static int __init q10_usb_diag_init(void)
{
	if (!of_machine_is_compatible("mediatek,mt6890"))
		return -ENODEV;
	usb_cc_proc = proc_create_single("q10_usb_cc_diag", 0400, NULL, cc_show);
	return usb_cc_proc ? 0 : -ENOMEM;
}

static void __exit q10_usb_diag_exit(void)
{
	proc_remove(usb_cc_proc);
}

module_init(q10_usb_diag_init);
module_exit(q10_usb_diag_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("COMPAL Q10 read-only USB Type-C diagnostics");
