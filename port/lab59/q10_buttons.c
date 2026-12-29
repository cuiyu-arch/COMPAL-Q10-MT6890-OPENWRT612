// SPDX-License-Identifier: GPL-2.0-only
/* CAT Q10 reset GPIO and read-only MT6330 power-key status. */
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/reboot.h>
#include <linux/slab.h>
#include <linux/spmi.h>

#define MT6330_ID_REG     0x000a
#define MT6330_TOPSTATUS  0x0018
/* MT6330 SDK PMIC_PWRKEY_DEB. One means released. */
#define MT6330_PWRKEY_RELEASED BIT(1)

struct q10_buttons {
	struct gpio_desc *reset;
	struct spmi_device *pmic;
};

static ssize_t state_show(struct device *dev, struct device_attribute *attr,
			  char *buf)
{
	struct q10_buttons *keys = dev_get_drvdata(dev);
	int reset = -1, power = -1;
	u8 status;

	if (keys->reset)
		reset = gpiod_get_value_cansleep(keys->reset);
	if (keys->pmic && kernel_can_power_off() &&
	    !spmi_ext_register_readl(keys->pmic, MT6330_TOPSTATUS, &status, 1))
		power = !(status & MT6330_PWRKEY_RELEASED);

	return sysfs_emit(buf, "%d %d\n", reset < 0 ? -1 : reset, power);
}
static DEVICE_ATTR_RO(state);

static struct attribute *q10_buttons_attrs[] = {
	&dev_attr_state.attr,
	NULL
};
ATTRIBUTE_GROUPS(q10_buttons);

static void q10_put_pmic(void *data)
{
	struct spmi_device *pmic = data;

	put_device(&pmic->dev);
}

static int q10_buttons_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct device_node *node;
	struct q10_buttons *keys;
	int err;
	u8 id[2];

	keys = devm_kzalloc(dev, sizeof(*keys), GFP_KERNEL);
	if (!keys)
		return -ENOMEM;

	node = of_parse_phandle(dev->of_node, "power-pmic", 0);
	if (node) {
		keys->pmic = spmi_find_device_by_of_node(node);
		of_node_put(node);
		if (!keys->pmic)
			return -EPROBE_DEFER;
		err = devm_add_action_or_reset(dev, q10_put_pmic, keys->pmic);
		if (err)
			return err;
		err = spmi_ext_register_readl(keys->pmic, MT6330_ID_REG, id, sizeof(id));
		if (err || id[0] != 0x30 || id[1] != 0x30) {
			dev_warn(dev, "MT6330 power button unavailable\n");
			keys->pmic = NULL;
		}
	}

	keys->reset = devm_gpiod_get_optional(dev, "reset", GPIOD_IN);
	if (IS_ERR(keys->reset)) {
		err = PTR_ERR(keys->reset);
		if (err == -EPROBE_DEFER)
			return err;
		dev_warn(dev, "reset GPIO unavailable: %d\n", err);
		keys->reset = NULL;
	}
	if (!keys->reset && !keys->pmic)
		return -ENODEV;

	platform_set_drvdata(pdev, keys);
	dev_info(dev, "button inputs: reset=%d power=%d\n",
		 !!keys->reset, !!keys->pmic && kernel_can_power_off());
	return 0;
}

static const struct of_device_id q10_buttons_of_match[] = {
	{ .compatible = "compal,q10-buttons" },
	{}
};
MODULE_DEVICE_TABLE(of, q10_buttons_of_match);

static struct platform_driver q10_buttons_driver = {
	.probe = q10_buttons_probe,
	.driver = {
		.name = "q10-buttons",
		.of_match_table = q10_buttons_of_match,
		.dev_groups = q10_buttons_groups,
	},
};
module_platform_driver(q10_buttons_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("CAT Q10 reset GPIO and MT6330 power button");
