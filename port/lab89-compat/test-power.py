"""Run power-policy functions from the actual build against a fake RT9467."""
from pathlib import Path
import subprocess, tempfile, sys
k = Path(sys.argv[1])
q = k/'drivers/q10'
def fn(file, sig):
    block=(q/file).read_text()
    a=block.index(sig)
    return block[a:block.index('\n}',a)+3]
c=r'''
#include <stdio.h>
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <string.h>
#define USB_ROLE_NONE 0
#define POWER_SUPPLY_STATUS_NOT_CHARGING 3
#define POWER_SUPPLY_STATUS_CHARGING 1
#define HZ 1000
#define atomic_read(x) (*(x))
#define time_before(x,y) ((long)((x)-(y))<0)
enum { PREPARE, CHARGER, VERIFY, TRACK, RECOVER, DATA, WAIT };
static unsigned long jiffies;
static int mode,fast=1,role,cc,id,fail,pe,pulses,regs[256],new_ctrl;
struct q10_power {
 int input_only,cv_fault,limit_fault,limits,error,adc_error,regn,status,ibat,junction,absent_count;
 int ts_raw,presence,requested,raw,ready,early_auto,manual,ref_fault,vbus,edges,held,verify,sampled;
 int vbat,stopping,suspended,owned,disabling,sw,usb_role,id_host,board,tries,client,legacy_dp,request_ms;
 int good,bc_wait,reclass,usb_protected,reprobing,data_checks,reset_pending,role_changing,prep,retries;
 int phase,paused,fast_verified,recover_detect,ref_te,seen_battery,cc;
 unsigned long reclass_after;
};
static int rd(struct q10_power*q,int a){return regs[a];}
static int get_id(struct q10_power*q){return id;}
static int cc_source(struct q10_power*q){return cc;}
static int usb_role_switch_get_role(int sw){return role;}
static int cell_field(struct q10_power*q,int a,int mask,int val){
 assert(a==2 && mask==1 && val==0);
 if(fail)return -EIO;
 regs[a]&=~1; return 0;
}
static void log_step(struct q10_power*q,const char *s,int i){}
static int refresh(struct q10_power*q){return fail;}
static int adc(struct q10_power*q,int reg){return reg==11?q->regn:q->ts_raw;}
static int checked(struct q10_power*q,int a,int m,int v){
 regs[a]=(regs[a]&~m)|v;
 if(new_ctrl)regs[2]|=1;
 return 0;
}
static int i2c_smbus_write_byte_data(int client,int reg,int value){pe++;return 0;}
static int update(struct q10_power*q,int a,int m,int v){if(a==0x13 && v==0x20)pulses++;return 0;}
static int boot_ms(void){return 2000;}
static void phase(struct q10_power*q,int p,int ms){q->phase=p;}
static int release_dpdm(struct q10_power*q){q->requested=0;q->fast_verified=0;return 0;}
static void throttle(struct q10_power*q,const char*why,int err){q->phase=RECOVER;q->fast_verified=0;}
static int limit_begin(struct q10_power*q){assert(!q->board);return 0;}
#define limit_default limit_begin
#define limit_tick limit_begin
static int safe_limit(struct q10_power*q){return 0;}
#define msleep(x) ((void)0)
static struct q10_power init(void){
 memset(regs,0,sizeof(regs));
 regs[0x50]=0x80;regs[0x13]=4;regs[2]=3;cc=2;
 id=fail=pe=pulses=role=mode=new_ctrl=0;fast=1;
 return (struct q10_power){.sw=1,.presence=-1,.absent_count=2,.ts_raw=320,.regn=11,.status=3,
     .junction=350,.vbus=5050000,.ntc_mc=-999999,.raw=4,.early_auto=1};
}
'''.replace('int vbat,','int ntc_mc,vbat,')
c+=fn('fast.c','static bool source_ok(')+fn('fast.c','static bool fast_input(')
c+=(q/'supply.inc').read_text()
for name in ('const char *battery_block','bool fast_battery','int request_fast','const char *session_block','void monitor_fast'):
    c+=fn('fast.c','static '+name+'(')
c+=fn('reference.c','static int snapshot(')
c+=fn('reference.c','static int probe_supply(')
c+=fn('reference.c','static bool retry_unclassified(')
c+=r'''
int main(void){
 struct q10_power q=init();
 q.absent_count=0;
 assert(!probe_supply(&q) && q.absent_count==2 && q.presence<0 && !q.input_only);
 for(int sensor=-1;sensor<=405;sensor++){
  q=init();q.absent_count=0;q.ts_raw=sensor;
  int rc=probe_supply(&q);
  if(sensor<1 || sensor>400)assert(rc<0);
  else {
   assert(!rc && q.presence<0);
   assert(q.absent_count==(sensor>256?2:0));
  }
  assert(regs[2]==3 && !pulses && !pe);
 }
 q=init();q.ts_raw=192;q.ntc_mc=25000;
 assert(!probe_supply(&q) && q.presence==1 && !q.absent_count);
 q=init();q.regn=0;assert(probe_supply(&q)<0);
 q=init();cc=1;assert(probe_supply(&q)<0);
 q=init();id=1;assert(probe_supply(&q)<0);
 q=init();
 assert(prepare_input_only(&q)==-EAGAIN && regs[2]==2 && !pulses && !pe);
 assert(!prepare_input_only(&q) && !request_fast(&q));
 assert(pulses==1 && !pe && q.phase==VERIFY && !q.fast_verified);
 q.vbus=9100000;
 monitor_fast(&q);assert(!q.fast_verified);
 monitor_fast(&q);assert(q.fast_verified && q.phase==TRACK && !q.limits);
 regs[2]|=1;monitor_fast(&q);assert(!q.fast_verified && !q.requested);
 for(int fault=0;fault<6;fault++){
  q=init();assert(prepare_input_only(&q)<0);assert(!request_fast(&q));
  q.vbus=9000000;monitor_fast(&q);monitor_fast(&q);assert(q.fast_verified);
  switch(fault){
   case 0:cc=0;break;case 1:q.vbus=10000000;break;case 2:q.vbus=8000000;break;
   case 3:regs[0x13]=5;break;case 4:q.junction=710;break;case 5:role=1;break;
  }
  monitor_fast(&q);assert(!q.fast_verified && !pe && pulses==1);
 }
 puts("PASS probe, 407 TS values, live disconnect, over/undervoltage, reclassification, thermal and role guards");
 for(int i=0;i<22;i++){
  q=init();
  switch(i){
  case 0:q.early_auto=0;break;case 1:q.ts_raw=0;break;case 2:q.ts_raw=401;break;
  case 3:q.ts_raw=210;break;case 4:mode=2;break;case 5:fast=0;break;case 6:q.vbus=6000000;break;
  case 7:q.junction=601;break;case 8:q.error=1;break;case 9:q.adc_error=1;break;
  case 10:q.edges=1;break;case 11:q.absent_count=1;break;case 12:cc=1;break;
  case 13:id=1;break;case 14:role=1;break;case 15:q.owned=1;break;
  case 16:regs[0x13]=2;break;case 17:regs[0x13]=5;break;case 18:regs[1]=1;break;
  case 19:regs[0x50]=0;break;case 20:regs[0x51]=0x10;break;case 21:q.cv_fault=1;break;
  }
  assert(prepare_input_only(&q)<0 && !q.input_only && regs[2]==3 && !pulses && !pe);
 }
 for(int i=0;i<12;i++){
  q=init();fail=i==0;assert(prepare_input_only(&q)<0);
  switch(i){
  case 1:q.status=1;break;case 2:q.ibat=50000;break;case 3:q.junction=601;break;
  case 4:regs[2]=-EIO;break;case 5:q.regn=0;break;case 6:q.adc_error=1;break;
  case 7:regs[0x13]=3;break;case 8:new_ctrl=1;break;case 9:q.edges=1;break;
  case 10:regs[2]=0;break;case 11:q.cv_fault=1;break;
  }
  assert(request_fast(&q)<0 && !q.requested && !pe && !pulses);
 }
 q=init();q.presence=1;q.status=1;q.vbat=3800000;q.ibat=300000;
 assert(request_fast(&q)<0 && !pe && !pulses);
 q.ntc_mc=25000;assert(!request_fast(&q) && pe==1 && pulses==1);
 for(int code=0;code<8;code++){
  q=init();q.ready=1;q.raw=regs[0x13]=code;jiffies=100;
  assert(!retry_unclassified(&q,code));
  jiffies+=12000;
  if(code==0||code==3||code==6){
   assert(retry_unclassified(&q,code) && q.reclass==1 && !pe && !pulses);
   assert(!retry_unclassified(&q,code));jiffies+=45000;
   assert(retry_unclassified(&q,code) && q.reclass==2);
   jiffies+=90000;assert(!retry_unclassified(&q,code));
  }else assert(!retry_unclassified(&q,code));
 }
 puts("PASS 9V: battery and input-only, 34 interlock faults, double VBUS, charge reset, 8 BC1.2 codes");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'power'
    subprocess.run(['gcc','-std=gnu11','-Wall','-Werror','-O2','-x','c','-','-o',exe],input=c,text=True,check=True)
    subprocess.run([exe],check=True)
