// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/init.h>
int x12_bundle_ccci_init(void);
int x12_bundle_ccci_rtc_init(void);
int x12_bundle_modem_cd_init(void);
int x12_bundle_md_clk_init(void);
int x12_bundle_ccci_hif_dpmaif_init(void);
static int init_status;
module_param(init_status,int,0444);
static int __init start(void)
{
 int r;
 r=x12_bundle_ccci_init();
 if(r){init_status=r;pr_err("X12 CCCI bundle: ccci_init failed %d; retained until reboot\n",r);return 0;}
 r=x12_bundle_ccci_rtc_init();
 if(r){init_status=r;pr_err("X12 CCCI bundle: ccci_rtc_init failed %d; retained until reboot\n",r);return 0;}
 r=x12_bundle_modem_cd_init();
 if(r){init_status=r;pr_err("X12 CCCI bundle: modem_cd_init failed %d; retained until reboot\n",r);return 0;}
 r=x12_bundle_md_clk_init();
 if(r){init_status=r;pr_err("X12 CCCI bundle: md_clk_init failed %d; retained until reboot\n",r);return 0;}
 r=x12_bundle_ccci_hif_dpmaif_init();
 if(r){init_status=r;pr_err("X12 CCCI bundle: ccci_hif_dpmaif_init failed %d; retained until reboot\n",r);return 0;}
 pr_info("X12 CCCI bundle: same MT6890 built-in paths initialized; reboot required for replacement\n");
 return 0;
}
module_init(start);
/* No module_exit: vendor lacks complete teardown. Keep code/IRQs resident. */
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("X12 MT6890 CCCI single-load development bundle");
