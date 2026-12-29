// SPDX-License-Identifier: GPL-2.0-only
/* P16 supply + externally powered USB host. The Lab37 DT opts out of
 * cell_guard and all active negotiation. No profile enables OTG boost. */
#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/mutex.h>
#include <linux/delay.h>
#include <linux/power_supply.h>
#include <linux/jiffies.h>
#include <linux/extcon.h>
#include <linux/of.h>
#include <linux/usb/role.h>
#include "direct-role.h"
struct q10_power {
 bool lab37, ready, failed;
 int mode, host_mv, role_rc;
 unsigned int stable;
 unsigned long guard_due;
 struct direct_sample input;
 const char *reason;
 int cv_mv;bool cv_fault;struct extcon_dev *edev;struct usb_role_switch *sw;
 struct delayed_work cable; bool stopped;bool detecting,requested;u8 saved;struct i2c_client *client;struct mutex lock;unsigned long sampled;int vbat,vbus,ibus,ibat,junction,status,ts_raw,ntc_mc,error;};
static int rd(struct q10_power *q,u8 reg){return i2c_smbus_read_byte_data(q->client,reg);}
#include "cell50e.h"
static int adc(struct q10_power *q,int channel)
{
 int ret,i,high,low;
 ret=i2c_smbus_write_byte_data(q->client,0x11,0);if(ret<0)return ret;
 ret=i2c_smbus_write_byte_data(q->client,0x11,(channel<<4)|1);if(ret<0)return ret;
 for(i=0;i<6;i++){msleep(35);ret=rd(q,0x11);if(ret<0)return ret;if(!(ret&1))break;}
 if(i==6)return -ETIMEDOUT;
 high=rd(q,0x44);if(high<0)return high;low=rd(q,0x45);if(low<0)return low;
 return high*256+low;
}
/* GLO_023.040 return_adc_to_temp_value, Image 0x82d3c4.
 * Table at 0xe879c8, -25 ... +65 C, TS_BAT ADC scaled by 25.
 * Reject open/short and out-of-table values instead of extrapolating.
 */
static const u16 ts_table[] = {
 6274, 6260, 6245, 6230, 6214, 6198, 6180, 6163, 6144, 6125,
 6105, 6084, 6063, 6041, 6018, 5995, 5970, 5945, 5919, 5893,
 5865, 5837, 5808, 5778, 5747, 5715, 5683, 5649, 5615, 5580,
 5544, 5507, 5470, 5431, 5392, 5351, 5311, 5269, 5226, 5183,
 5139, 5094, 5049, 5002, 4956, 4908, 4860, 4811, 4762, 4711,
 4661, 4610, 4559, 4507, 4455, 4402, 4349, 4296, 4242, 4188,
 4135, 4080, 4026, 3971, 3917, 3862, 3807, 3752, 3698, 3643,
 3589, 3534, 3480, 3425, 3372, 3318, 3264, 3211, 3158, 3105,
 3053, 3001, 2950, 2899, 2848, 2798, 2748, 2699, 2651, 2603,
 2555,
};
static int ntc_mc(int raw)
{
 int i, x=raw*25;
 if(raw<0 || x>ts_table[0] || x<ts_table[ARRAY_SIZE(ts_table)-1])
  return -999999;
 for(i=1;i<ARRAY_SIZE(ts_table);i++)
  if(x>=ts_table[i])
   return (i-25)*1000-(x-ts_table[i])*1000/(ts_table[i-1]-ts_table[i]);
 return -999999;
}
static int refresh(struct q10_power *q)
{
 int raw,aicr,ichg,stat,power;
 if(q->sampled && time_before(jiffies,q->sampled+5*HZ))return q->error;
 q->sampled=jiffies;q->error=-EIO;
 stat=rd(q,0x42);power=rd(q,0x50);if(stat<0||power<0)return q->error;
 q->status=(power&0x80)?(((stat>>6)&3)==1?POWER_SUPPLY_STATUS_CHARGING:((stat>>6)&3)==2?POWER_SUPPLY_STATUS_FULL:POWER_SUPPLY_STATUS_NOT_CHARGING):POWER_SUPPLY_STATUS_DISCHARGING;
 raw=adc(q,4);if(raw<0)return q->error=raw;q->vbat=raw*5000;
 q->vbus=q->ibus=q->ibat=0;
 if(power&0x80){
  raw=adc(q,1);if(raw>=0)q->vbus=raw*25000;
  aicr=rd(q,3);ichg=rd(q,7);if(aicr<0||ichg<0)return q->error;
  aicr=100000+((aicr>>2)&63)*50000;ichg=100000+((ichg>>2)&63)*100000;
  raw=adc(q,8);if(raw<0)return q->error=raw;q->ibus=raw*50000;if(aicr<400000)q->ibus=q->ibus*67/100;
  raw=adc(q,9);if(raw<0)return q->error=raw;q->ibat=raw*50000;
  if(ichg<=450000)q->ibat=q->ibat*57/100;else if(ichg<=850000)q->ibat=q->ibat*63/100;
 }
 q->ts_raw=adc(q,11);
 if(q->ts_raw>=0){msleep(35);q->ts_raw=adc(q,6);}
 q->ntc_mc=ntc_mc(q->ts_raw);
 raw=adc(q,12);q->junction=raw<0?-10000:(raw*2-40)*10;
 q->error=0;return 0;
}
static enum power_supply_property props[]={POWER_SUPPLY_PROP_STATUS,POWER_SUPPLY_PROP_VOLTAGE_NOW,POWER_SUPPLY_PROP_CURRENT_NOW,POWER_SUPPLY_PROP_POWER_NOW};
static int get(struct power_supply *psy,enum power_supply_property p,union power_supply_propval *v)
{
 struct q10_power *q=power_supply_get_drvdata(psy);int ret;
 mutex_lock(&q->lock);ret=refresh(q);if(ret)goto out;
 switch(p){case POWER_SUPPLY_PROP_STATUS:v->intval=q->status;break;
 case POWER_SUPPLY_PROP_VOLTAGE_NOW:v->intval=q->vbat;break;
 case POWER_SUPPLY_PROP_CURRENT_NOW:if(q->status==POWER_SUPPLY_STATUS_DISCHARGING){ret=-ENODATA;break;}v->intval=q->ibat;break;
 case POWER_SUPPLY_PROP_POWER_NOW:if(q->status==POWER_SUPPLY_STATUS_DISCHARGING){ret=-ENODATA;break;}v->intval=div_s64((s64)q->vbat*q->ibat,1000000);break;
 default:ret=-EINVAL;}
out:mutex_unlock(&q->lock);return ret;
}
static const struct power_supply_desc desc={.name="q10-rt9467",.type=POWER_SUPPLY_TYPE_BATTERY,.properties=props,.num_properties=ARRAY_SIZE(props),.get_property=get};
static ssize_t telemetry_show(struct device *dev,struct device_attribute *attr,char *buf)
{
 struct q10_power *q=dev_get_drvdata(dev);int ret;
 mutex_lock(&q->lock);ret=refresh(q);
 if(!ret)ret=sysfs_emit(buf,"vbat_uv=%d\nvbus_uv=%d\nibus_ua=%d\nibat_ua=%d\ncharger_junction_decic=%d\nstatus=%d\n",q->vbat,q->vbus,q->ibus,q->ibat,q->junction,q->status);
 if(ret>0){
  ret+=sysfs_emit_at(buf,ret,"ts_bat_raw=%d\n",q->ts_raw);
  if(q->ntc_mc>=-25000)ret+=sysfs_emit_at(buf,ret,"ntc_mc=%d\n",q->ntc_mc);
 }
 mutex_unlock(&q->lock);return ret;
}
static DEVICE_ATTR_RO(telemetry);

static int cc_source(struct q10_power *q)
{
 struct device *dev = bus_find_device_by_name(&i2c_bus_type, NULL, "4-0047");
 struct i2c_client *cc;
 int s = -ENODEV;
 if (!dev)
  return s;
 cc = i2c_verify_client(dev);
 if (cc && cc->adapter == q->client->adapter &&
     !strcmp(cc->name, "q10-sgm7220") && device_is_bound(dev))
  s = i2c_smbus_read_byte_data(cc, 9);
 put_device(dev);
 return s < 0 ? s : s >> 6;
}

static bool p16_sink(struct q10_power *q)
{
 int pg=rd(q,0x50);
 return q->ready && !q->lab37 && !q->cv_fault &&
        (q->mode==DIRECT_AUTO || q->mode==DIRECT_DEVICE) &&
        q->sw && usb_role_switch_get_role(q->sw)==USB_ROLE_DEVICE &&
        pg>=0 && (pg&0x80) && extcon_get_state(q->edev,EXTCON_USB_HOST)==0 &&
        cc_source(q)==2;
}
#include "p16-charge.c"

static struct direct_sample sample_port(struct q10_power *q)
{
 struct direct_sample s;
 s.cc=cc_source(q);
 s.id=extcon_get_state(q->edev,EXTCON_USB_HOST);
 s.pg=rd(q,0x50);
 s.ctrl=rd(q,1);
 return s;
}

/* Called with q->lock held. Do not use cached power telemetry to admit
 * a new host. Sample the connector again after the ADC conversion. */
static void direct_step(struct q10_power *q)
{
 struct direct_sample first=sample_port(q);
 enum usb_role want, actual;
 int mv=-1, rc=0;
 int mode=q->ready?q->mode:DIRECT_DEVICE;
 q->input=first;
 if (!direct_block(mode,first)) {
  int raw=adc(q,1);
  if (raw>=0) mv=raw*25;
  q->input=sample_port(q);
 }
 q->host_mv=mv;
 want=direct_decide(mode,first,q->input,mv,&q->reason);
 if ((want!=USB_ROLE_DEVICE || q->cv_fault) && release_dpdm(q)<0) {
  want=USB_ROLE_NONE;
  q->reason="dpdm-busy";
 }
 if (want==USB_ROLE_HOST && q->cv_fault) {
  want=USB_ROLE_NONE;
  q->reason="cv-fault";
 }
 if (want==USB_ROLE_HOST) {
  if (q->stable<2) q->stable++;
  if (q->stable<2 || q->failed) {
   want=USB_ROLE_NONE;
   q->reason=q->failed?"host-failed":"checking";
  }
 } else {
  q->stable=0;
  if (first.cc==0 || (mode!=DIRECT_DOCK && first.cc==2)) q->failed=false;
 }
 if (!q->sw) { q->reason="controller-missing"; return; }
 actual=usb_role_switch_get_role(q->sw);
 if (want==actual) return;
 rc=usb_role_switch_set_role(q->sw,want);
 actual=usb_role_switch_get_role(q->sw);
 if (!rc && actual!=want) rc=-EIO;
 if (!rc && want==USB_ROLE_HOST) {
  q->input=sample_port(q);
  if (direct_block(mode,q->input)) rc=-EAGAIN;
 }
 if (rc) {
  if (want==USB_ROLE_HOST) q->failed=true;
  q->reason=want==USB_ROLE_HOST?"host-failed":"role-failed";
  if (actual!=USB_ROLE_NONE) usb_role_switch_set_role(q->sw,USB_ROLE_NONE);
 }
 q->role_rc=rc;
 dev_info_ratelimited(&q->client->dev,
   "P16 data role=%s rc=%d reason=%s cc=%d host_id=%d vbus_mv=%d\n",
   usb_role_string(usb_role_switch_get_role(q->sw)),rc,q->reason,
   q->input.cc,q->input.id,mv);
}

static void p16_cable(struct work_struct *work)
{
 struct q10_power *q=container_of(to_delayed_work(work),struct q10_power,cable);
 struct device_node *np;
 mutex_lock(&q->lock);
 if(q->stopped)goto out;
 if(!q->lab37 && (!q->guard_due || time_after_eq(jiffies,q->guard_due))){
  cell_guard(q);
  q->guard_due=jiffies+HZ;
 }
 if(!q->sw){
  np=of_find_node_by_path("/usb@11201000");
  if(np){
   q->sw=usb_role_switch_find_by_fwnode(of_fwnode_handle(np));
   of_node_put(np);
   if(IS_ERR(q->sw))q->sw=NULL;
  }
 }
 direct_step(q);
 mod_delayed_work(system_wq,&q->cable,q->stable?msecs_to_jiffies(250):HZ);
out:
 mutex_unlock(&q->lock);
}
static void p16_stop(void *arg)
{
 struct q10_power *q=arg;
 mutex_lock(&q->lock);
 q->stopped=true;
 release_dpdm(q);
 if(q->sw){
  usb_role_switch_set_role(q->sw,USB_ROLE_NONE);
  usb_role_switch_put(q->sw);q->sw=NULL;
 }
 mutex_unlock(&q->lock);
 cancel_delayed_work_sync(&q->cable);
}
static void p16_shutdown(struct i2c_client *c){p16_stop(i2c_get_clientdata(c));}
static ssize_t port_show(struct device *dev,struct device_attribute *a,char *buf)
{
 struct q10_power *q=dev_get_drvdata(dev);
 int ret;
 enum usb_role role;
 mutex_lock(&q->lock);
 role=q->sw?usb_role_switch_get_role(q->sw):USB_ROLE_NONE;
 ret=sysfs_emit(buf,"profile=p16\ncompat=%s\ndata_host=1\nsink_host=1\nready=%d\npresence=-1\nphase=%s\nrole=%s\n"
                     "host_status=%s\nhost_mv=%d\ncc=%d\nid_host=%d\npower_stat=%d\nctrl1=%d\nrole_rc=%d\n",
     q->lab37?"lab37":"lab73",q->ready,
     role==USB_ROLE_HOST?"host":role==USB_ROLE_DEVICE?"data":"wait",
     usb_role_string(role),q->reason,q->host_mv,q->input.cc,q->input.id,
     q->input.pg,q->input.ctrl,q->role_rc);
 mutex_unlock(&q->lock);
 return ret;
}
static DEVICE_ATTR_RO(port);

static ssize_t data_mode_store(struct device *dev,struct device_attribute *attr,
                               const char *buf,size_t count)
{
 struct q10_power *q=dev_get_drvdata(dev);
 unsigned int mode;
 if(kstrtouint(buf,10,&mode) || mode>DIRECT_DOCK)return -EINVAL;
 mutex_lock(&q->lock);
 if(q->stopped || (q->ready && q->mode!=mode)){
  mutex_unlock(&q->lock);
  return -EBUSY;
 }
 q->ready=true;
 q->mode=mode;
 mod_delayed_work(system_wq,&q->cable,0);
 mutex_unlock(&q->lock);
 return count;
}
static DEVICE_ATTR_WO(data_mode);
static struct attribute *attrs[]={&dev_attr_port.attr,&dev_attr_data_mode.attr,&dev_attr_negotiate.attr,&dev_attr_source.attr,&dev_attr_telemetry.attr,NULL};
static const struct attribute_group group={.name="q10_power",.attrs=attrs};
static int probe(struct i2c_client *c)
{
 struct q10_power *q;struct power_supply_config cfg={};int id,ret;
 id=i2c_smbus_read_byte_data(c,0x40);if(id<0)return id;if((id>>4)!=9)return -ENODEV;
 q=devm_kzalloc(&c->dev,sizeof(*q),GFP_KERNEL);if(!q)return -ENOMEM;q->client=c;mutex_init(&q->lock);cfg.drv_data=q;cfg.of_node=c->dev.of_node;
 q->lab37=of_device_is_compatible(c->dev.of_node,"compal,q10-rt9467-p16-lab37");
 q->reason="startup";
 q->host_mv=-1;
 if(!q->lab37 && cell_guard(q))return -EIO;
 q->edev=extcon_get_edev_by_phandle(&c->dev,0);
 if(IS_ERR(q->edev))return PTR_ERR(q->edev);
 INIT_DELAYED_WORK(&q->cable,p16_cable);
 ret=devm_add_action_or_reset(&c->dev,p16_stop,q);if(ret)return ret;
 i2c_set_clientdata(c,q);ret=devm_device_add_group(&c->dev,&group);if(ret)return ret;
 dev_info(&c->dev,"Lab73 P16 external USB host, supply=%s revision=%x\n",
          q->lab37?"lab37":"lab73",id);
 ret=PTR_ERR_OR_ZERO(devm_power_supply_register(&c->dev,&desc,&cfg));
 if(!ret)mod_delayed_work(system_wq,&q->cable,0);
 return ret;
}
static const struct of_device_id match[]={
 {.compatible="compal,q10-rt9467-p16legacy"},
 {.compatible="compal,q10-rt9467-p16-lab37"},{}
};
MODULE_DEVICE_TABLE(of,match);
static struct i2c_driver q10_p16_driver={.shutdown=p16_shutdown,.driver={.name="q10-power-p16",.of_match_table=match},.probe=probe};
module_i2c_driver(q10_p16_driver);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Q10 P16 external power and MTU3 data role");
