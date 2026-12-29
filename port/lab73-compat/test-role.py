"""Compile the shipped decision + transition code with fake I2C and MTU3."""
from pathlib import Path
import tempfile
import subprocess

src = Path(__file__).resolve().parent
c = (src / 'p16-power.c').read_text()
common = (src.parent / 'lab37/p16-charge.c').read_text()
assert common == (src.parent / 'lab56/p16-charge.c').read_text()
assert 'if(!q->lab37 && cell_guard(q))' in c and 'if(!q->lab37 && (!q->guard_due' in c
assert 'start_otg' not in c and c.count('i2c_smbus_write_byte_data') == 2
assert all('q->client,0x11,' in line for line in c.splitlines() if 'i2c_smbus_write_byte_data' in line)
code = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
enum usb_role {USB_ROLE_NONE, USB_ROLE_HOST, USB_ROLE_DEVICE};
#include "direct-role.h"
#define dev_info_ratelimited(...) ((void)0)
#define EXTCON_USB_HOST 1
struct q10_power {
 int mode,host_mv,stable,role_rc,sw,edev;
 bool ready,failed,cv_fault,lab37;
 const char *reason;
 struct direct_sample input;
};
static struct direct_sample live;
static enum usb_role role, asked;
static int vbus,release_error,role_error,detach,ignore;
static int rd(struct q10_power *q,int reg){assert(reg==0x50);return live.pg;}
static int extcon_get_state(int edev,int id){return live.id;}
static int cc_source(struct q10_power *q){return live.cc;}
static struct direct_sample sample_port(struct q10_power *q){return live;}
static int release_dpdm(struct q10_power *q){return release_error;}
static enum usb_role usb_role_switch_get_role(int sw){return role;}
static int usb_role_switch_set_role(int sw,enum usb_role r){
 asked=r;
 if(r==USB_ROLE_HOST && role_error)return -EIO;
 if(!ignore)role=r;
 if(detach==2)live.cc=0;
 if(detach==4)live.ctrl=1;
 return 0;
}
static int adc(struct q10_power *q,int ch){
 assert(ch==1);
 if(detach==1)live.id=0;
 if(detach==3)live.cc=1;
 return vbus;
}
''' + c[c.index('static bool p16_sink'):c.index('#include "p16-charge.c"')] + \
    c[c.index('static void direct_step'):c.index('static void p16_cable')] + r'''
int main(void){
 const char *why;
 unsigned tests=0;
 for(int cc=-1;cc<=3;cc++)for(int id=-1;id<=1;id++)for(int mode=0;mode<=3;mode++)
 for(int pg=-1;pg<=255;pg++)for(int ctrl=-1;ctrl<=7;ctrl++)for(int j=0;j<6;j++){
  int mv=(int[]){-1,4499,4500,5500,5501,9000}[j];
  struct direct_sample s={cc,id,pg,ctrl};
  enum usb_role r=direct_decide(mode,s,s,mv,&why);
  bool cable=(mode==3 ? cc==2 && id==0 : (mode==0||mode==2) && cc==1 && id==1);
  bool host=cable && pg>=128 && !(pg&16) &&
    ctrl>=0 && !(ctrl&5) && (j==2||j==3);
  bool device=(mode==0||mode==1) && cc==2 && id==0 && pg>=128;
  assert((r==USB_ROLE_HOST)==host && (r==USB_ROLE_DEVICE)==device && why);
  tests++;
 }
 for(int compat=0;compat<2;compat++){
  struct q10_power q={.sw=1,.lab37=compat};
  struct direct_sample hub={1,1,128,0},pc={2,0,128,0};
  live=hub;vbus=200;
  direct_step(&q);assert(role==USB_ROLE_NONE); /* before UCI */
  q.ready=true;
  direct_step(&q);assert(role==USB_ROLE_NONE);
  direct_step(&q);assert(role==USB_ROLE_HOST && q.host_mv==5000);
  assert(!p16_sink(&q));
  live.pg=0;direct_step(&q);assert(role==USB_ROLE_NONE);
  live=pc;direct_step(&q);assert(role==USB_ROLE_DEVICE && p16_sink(&q)==!compat);
  q.mode=DIRECT_HOST;direct_step(&q);direct_step(&q);assert(role==USB_ROLE_NONE);
  q.mode=DIRECT_DEVICE;live=hub;direct_step(&q);direct_step(&q);assert(role==USB_ROLE_NONE);
  q.mode=DIRECT_AUTO;
  release_error=-EIO;direct_step(&q);direct_step(&q);assert(role==USB_ROLE_NONE);
  release_error=0;
  direct_step(&q);detach=1;direct_step(&q);assert(role==USB_ROLE_NONE);
  detach=0;live=hub;direct_step(&q);detach=2;direct_step(&q);
  assert(role==USB_ROLE_NONE && q.failed);
  detach=0;direct_step(&q);assert(!q.failed);
  q.mode=DIRECT_HOST;
  live=hub;role_error=1;direct_step(&q);direct_step(&q);
  assert(q.failed && role==USB_ROLE_NONE);
  role_error=0;direct_step(&q);assert(role==USB_ROLE_NONE);
  live.cc=0;direct_step(&q);live=hub;direct_step(&q);direct_step(&q);
  assert(role==USB_ROLE_HOST);
  vbus=360;direct_step(&q);assert(role==USB_ROLE_NONE);
  vbus=200;ignore=1;direct_step(&q);direct_step(&q);assert(q.failed && role==USB_ROLE_NONE);
  ignore=0;
  q=(struct q10_power){.sw=1,.lab37=compat,.mode=DIRECT_DOCK,.ready=true};
  live=hub;direct_step(&q);direct_step(&q);assert(role==USB_ROLE_NONE);
  live=pc;role=USB_ROLE_DEVICE;assert(!p16_sink(&q));
  direct_step(&q);assert(role==USB_ROLE_NONE && q.stable==1);
  detach=3;direct_step(&q);assert(role==USB_ROLE_NONE && !q.stable);
  live=pc;detach=0;direct_step(&q);direct_step(&q);
  assert(role==USB_ROLE_HOST && !strcmp(q.reason,"sink-host") && !p16_sink(&q));
  vbus=360;direct_step(&q);assert(role==USB_ROLE_NONE);
  vbus=200;direct_step(&q);detach=4;direct_step(&q);
  assert(q.failed && role==USB_ROLE_NONE);
  live=pc;detach=0;direct_step(&q);direct_step(&q);
  assert(q.failed && role==USB_ROLE_NONE);
  live.cc=0;direct_step(&q);assert(!q.failed);
  live=pc;direct_step(&q);direct_step(&q);assert(role==USB_ROLE_HOST);
  live.id=-EIO;direct_step(&q);assert(role==USB_ROLE_NONE);
  live=pc;release_error=-EIO;direct_step(&q);direct_step(&q);
  assert(role==USB_ROLE_NONE);release_error=0;
  q.cv_fault=true;direct_step(&q);direct_step(&q);assert(role==USB_ROLE_NONE);
  q.cv_fault=false;direct_step(&q);direct_step(&q);assert(role==USB_ROLE_HOST);
  live.cc=0;direct_step(&q);assert(role==USB_ROLE_NONE);
 }
 printf("PASS %u input cases and both profile transition sequences\n",tests);
}
'''
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'roles'
    subprocess.run(['cc', '-I', src, '-std=c11', '-O2', '-Wall', '-Werror', '-x', 'c',
                    '-', '-o', exe], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
