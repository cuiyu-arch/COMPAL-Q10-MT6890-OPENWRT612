// SPDX-License-Identifier: GPL-2.0-only
/* CAT-Q10 stock GPIO LEDs and MT6330 ISINK1/2. GPIO6 is undocumented. */
#include <linux/module.h>
#include <linux/of.h>
#include <linux/spmi.h>
#include <linux/gpio/driver.h>
#include <linux/gpio/consumer.h>
#include <linux/gpio/machine.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/workqueue.h>
#include <linux/uaccess.h>
#include "led-pattern.h"

static const unsigned int pins[] = {9,116,12,19};
static struct gpio_desc *lights[4];
static struct spmi_device *pm;
static unsigned int state, frame, failures;
static unsigned long last_update;
static int match_gpio(struct gpio_chip *gc, const void *arg)
{
 return gc->parent && gc->ngpio > 116 &&
  of_device_is_compatible(gc->parent->of_node,"mediatek,mt6880-pinctrl");
}

static int masked(u16 addr, u8 mask, u8 val)
{
 u8 old;
 int err = spmi_ext_register_readl(pm,addr,&old,1);
 if (err) return err;
 val = (old & ~mask) | (val & mask);
 return old == val ? 0 : spmi_ext_register_writel(pm,addr,&val,1);
}

static void power_led_init(void)
{
 struct device_node *np = of_find_compatible_node(NULL,NULL,"compal,q10-mt6330-rf");
 int i;
 u8 id[2];
 if (!np) return;
 pm = spmi_find_device_by_of_node(np);
 of_node_put(np);
 if (!pm) return;
 if (spmi_ext_register_readl(pm,0xa,id,2) || id[0]!=0x30 || id[1]!=0x30)
  goto fail;
 /* SDK leds-mt6330, PWM, low current step, channels 1 and 2 only. */
 if (masked(0x228c,0x60,0) || masked(0x218e,0x16,0)) goto fail;
 for (i=1;i<=2;i++)
  if (masked(0x221f+i,0xc0,0) || masked(0x2287+i,0xe0,0x20) ||
      masked(0x2207+6*i,0xff,0) || masked(0x2208+6*i,0xff,0) ||
      masked(0x2209+6*i,0xff,0xc0)) goto fail;
 return;
fail:
 spmi_device_put(pm);
 pm = NULL;
 failures++;
}

static void tick(struct work_struct *w);
static DECLARE_DELAYED_WORK(timer_work,tick);
static void tick(struct work_struct *w)
{
 static unsigned int phase, boot, prev;
 unsigned int s=READ_ONCE(state), wifi=s&3, net=(s>>2)&7, bat=s>>5, bits;
 unsigned long stamp=READ_ONCE(last_update);
 int i;

 if (boot < LED_BOOT_TICKS) {
  bits=led_boot_frame(boot++);
 } else if (!stamp || time_after(jiffies,stamp+45*HZ)) {
  /* Until the first sample (or if the daemon stops), report nothing. */
  bits=0;
  phase=0;
 } else {
  bits=led_status_frame(wifi,net,bat,phase);
  phase=(phase+1)%(2*LED_CYCLE_TICKS);
 }
 for (i=0;i<4;i++)
  if (lights[i] && ((bits^prev)&BIT(i)))
   gpiod_set_value_cansleep(lights[i],!!(bits&BIT(i)));
 if (pm && ((bits^prev)&0x60) && failures<4 && masked(0x228c,0x60,bits)) {
  failures++;
  bits=(bits&~0x60)|(prev&0x60);
 }
 WRITE_ONCE(frame,bits);
 prev=bits;
 schedule_delayed_work(&timer_work,msecs_to_jiffies(LED_TICK_MS));
}

static ssize_t set_led(struct file *f,const char __user *data,size_t n,loff_t *pos)
{
 unsigned int wifi,net,bat;
 char buf[24];
 if (!n || n>=sizeof(buf)) return -EINVAL;
 if (copy_from_user(buf,data,n)) return -EFAULT;
 buf[n]=0;
 if (sscanf(buf,"%u %u %u",&wifi,&net,&bat)!=3 || wifi>2 ||
     (net && net!=3 && net!=4 && net!=5) || bat>7) return -EINVAL;
 WRITE_ONCE(state,wifi|(net<<2)|(bat<<5));
 WRITE_ONCE(last_update,jiffies);
 return n;
}
static int show_led(struct seq_file *s,void *arg)
{
 unsigned int v=READ_ONCE(state);
 seq_printf(s,"gpio=%d%d%d%d pmic=%d errors=%u wifi=%u network=%u battery=%u frame=%u\n",
  !!lights[0],!!lights[1],!!lights[2],!!lights[3],!!pm,READ_ONCE(failures),
  v&3,(v>>2)&7,v>>5,READ_ONCE(frame));
 return 0;
}
static int open_led(struct inode *i,struct file *f){return single_open(f,show_led,NULL);}
static const struct proc_ops ops={
 .proc_open=open_led,.proc_read=seq_read,.proc_write=set_led,
 .proc_lseek=seq_lseek,.proc_release=single_release
};
static int __init q10_led_init(void)
{
 struct gpio_device *gd;
 struct gpio_chip *gc;
 int i;
 if (!of_machine_is_compatible("mediatek,evb6890v1_64_cpe_nand")) return -ENODEV;
 gd=gpio_device_find(NULL,match_gpio);
 gc=gd ? gpio_device_get_chip(gd) : NULL;
 if (gc)
  for (i=0;i<4;i++) {
   lights[i]=gpiochip_request_own_desc(gc,pins[i],"q10-led",GPIO_ACTIVE_HIGH,GPIOD_OUT_LOW);
   if (IS_ERR(lights[i])) lights[i]=NULL;
  }
 power_led_init();
 proc_create("q10_led",0600,NULL,&ops);
 schedule_delayed_work(&timer_work,0);
 return 0;
}
late_initcall_sync(q10_led_init);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Q10 three status lights");
