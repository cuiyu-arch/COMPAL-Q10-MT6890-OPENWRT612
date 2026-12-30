"""Build both explicit direct profiles with exclusive kernel DPDM ownership."""
from pathlib import Path
import sys
base=Path(sys.argv[1])/'drivers/q10'
p=base/'p16-power.c'
s=p.read_text()
def sub(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
sub('cell_guard and all active negotiation','cell_guard and current overrides')
sub('#include "direct-role.h"', '#include "direct-role.h"\n#include "usb-board.h"')
sub(' bool lab37, ready, failed;', ''' bool lab37, ready, failed, probing, verified, done;
 int sink_mv;''')
sub(s[s.index('static bool p16_sink'):s.index('static struct direct_sample sample_port')], '')
sub('/* Called with q->lock held.', '#include "direct-sink.inc"\n\n/* Called with q->lock held.')
sub(' direct_step(q);', ''' if(q10_mtu3_ready() && q->sw){
  if(!own_supply(q))direct_step(q);
  else if(usb_role_switch_get_role(q->sw)!=USB_ROLE_NONE)
   q->role_rc=usb_role_switch_set_role(q->sw,USB_ROLE_NONE);
 }else if(q->verified || q->requested || q->detecting){
  /* Before late_initcall there is no switch. Continue monitoring. */
  q->probing=true;
  if(!q10_mtu3_ready())own_supply(q);
  else sink_exit(q,"controller-missing");
  q->probing=false;
 }''')
sub('q->stable?msecs_to_jiffies(250):HZ','(q->stable || q->requested || !q->sw)?msecs_to_jiffies(250):HZ')
sub(' q->ready=true;', ''' if(mode!=DIRECT_AUTO && release_dpdm(q)){
  mutex_unlock(&q->lock);
  return -EIO;
 }
 q->ready=true;''')
sub('role_rc=%d\\n",','role_rc=%d\\ninput_only=1\\nsupply_ok=%d\\nsink_mv=%d\\n",')
sub('q->input.pg,q->input.ctrl,q->role_rc);','q->input.pg,q->input.ctrl,q->role_rc,q->verified,q->sink_mv);')
sub('&dev_attr_negotiate.attr,&dev_attr_source.attr,','')
sub(' q->host_mv=-1;', ''' q->host_mv=q->sink_mv=-1;
 /* The direct DT, not a missing temperature reading, selects this policy. */
 if(cell_field(q,2,1,0))return -EIO;''')
sub(' i2c_set_clientdata(c,q);ret=', ''' probe_supply_only(q);
 i2c_set_clientdata(c,q);ret=''')
sub(' if(!q->sw){\n  np=', ' if(!q->sw && q10_mtu3_ready()){\n  np=')
sub(' if (want==USB_ROLE_HOST && q->cv_fault)', ''' if (want==USB_ROLE_DEVICE) {
  int raw=adc(q,1);
  q->input=sample_port(q);
  if (raw<180 || raw>220 || q->input.cc!=2 || q->input.id ||
      q->input.pg<0 || (q->input.pg&0x90)!=0x80 ||
      q->input.ctrl<0 || (q->input.ctrl&7)) {
   want=USB_ROLE_NONE;
   q->reason="input-range";
  }
 }
 if (want==USB_ROLE_HOST && q->cv_fault)''')
p.write_text(s)
(base/'direct-sink.inc').write_bytes(Path(__file__).with_name('direct-sink.inc').read_bytes())
print('PASS P16 and Lab37 synchronous probe overlay')
