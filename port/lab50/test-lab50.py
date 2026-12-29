"""Lab50 device-free regression tests. No active network or real AP writes."""
from pathlib import Path
import subprocess,tempfile,os,time
src=Path(__file__).resolve().parent
out=src.parents[1]/'out/lab50'
r=Path((out/'last').read_text().strip())/'root'
def run(*args,**kw):
 return subprocess.run(args,check=True,text=True,**kw)

with tempfile.TemporaryDirectory() as temp:
 t=Path(temp)
 # Compile real code, changing only the three roots for the simulation.
 for p in ['ram','proc']: (t/p).mkdir()
 (t/'ram/timeline').write_text('ap_tx=666 ap_errors=8\n'*1300)
 (t/'proc/q10_ppe_status').write_text('secret=1234 hard_drop=12 wifi_busy=4\n')
 (t/'proc/uptime').write_text('444.44 800.00\n')
 (t/'proc/q10_ppe_faults').write_text('event age_ms code\n1 1023 11\n')
 exe=t/'diag'
 run('aarch64-linux-gnu-gcc','-Os','-static',src/'diag.c','-o',exe,*[
  '-D'+a+'="'+str(t/b)+'"' for a,b in [('STORE','logs'),('RAM','ram'),('PROC','proc')]])
 def check(op,rc=0):
  v=subprocess.run(['qemu-aarch64',exe,op],capture_output=True,text=True)
  assert v.returncode==rc,(op,v)
  return v.stdout
 assert 'flash_active=1' in check('init')
 log=t/'logs'
 for kind in ['ppe','wifi','load']:
  for _ in range(6):check(kind)
  assert len(list(log.glob(kind+'-*.log')))==4
 for p in log.glob('*.log'):
  data=p.read_text()
  assert 0<p.stat().st_size<=32768 and (p.stat().st_mode&0o777)==0o600
  assert 'secret' not in data and 'hard_drop 12' in data and '1 1023 11' in data
  assert 'ap_tx=666' in data
 (log/'start').write_text(str(int(time.time())-86401))
 assert 'flash_active=0' in check('init')
 check('ppe',2)
 check('on');check('load');check('off');check('wifi',2)
 assert 'flash_active=0' in check('init')
 (log/'start').write_text(str(int(time.time())+900))
 check('load',2)
 print('PASS Lab50 storage ARM64, rotation, mode, filter, expiry, rollback, reboot, off')
 # Replay real close gate with the same host stubs as the original tests.
 g=(src/'test-tail.py').read_text()
 prefix=g.split("tests=r'''",1)[1].split("''' + (s/'tail.inc')",1)[0]
 c='#define PATCHED 1\n'+prefix+(src/'ppe/tail.inc').read_text()+(src/'close-case.c').read_text()
 c=c.replace('replay();return 0;', '''replay();
 assert(q50_early==24 && q50_late==2);
 for(int i=0;i<35;i++){
  struct q28_event x={.key=8,.serial=1,.path=2,.state=BIND,.drop_code=Q30_IDENTITY,.len=54+i};
  q28_record(&x,false);
 }
 assert(q50_identity==35 && q50_fault_count==35 && q50_faults[2].len==88);
 return 0;''')
 run('gcc','-O2','-x','c','-','-o',t/'close',input=c)
 run(t/'close')
 print('PASS Lab50 teardown classification, identity rejection, ring wrap')
 # Use firmware ash and real shell functions with mocked ubus, iw and UCI.
 sh=(r/'usr/libexec/q10-wifi-watch').read_text()
 assert sh==(src/'q10-wifi-watch').read_text()
 sh=sh.split('umask 077')[0].replace('/tmp/q10-wifi50-disable',str(t/'disable'))
 f=t/'test.sh'
 f.write_text(sh+r'''
dir=$PWD/ram; dev=$dir; dbg=$dir/debug; rows=0
mkdir -p "$dev/statistics"
echo 40 > "$dev/statistics/rx_packets"
printf 'tx_pending=14\nnum_tx_timeout=1\nwmm_tx_pending[2]:0\nwmm_tx_pending[1]=12\ntcp_ack_drop_cnt=5\n' > "$dbg"
sleep(){ :; }
logger(){ :; }
persist(){ :; }
uci(){
 case "$*" in
  *dev_ifname*|*default_radio0.ifname*) echo uap0;;
  *band*) echo 5g;;
  *disabled*) echo 0;;
  *default_radio0.device*) echo radio0;;
 esac
}
timeout(){
 shift 3
 if [ "$1" = iw ];then
  printf 'Station test\n inactive time: 23000 ms\n'
  if [ "$multi" = 1 ];then printf 'Station client2\n inactive time: 10 ms\n';fi
 else "$@"; fi
}
ubus(){
 [ "$3" = call ] && [ "$4" = network.wireless ] && [ "$6" = '{"device":"radio0"}' ] || exit 99
 echo "$5" >> "$dir/actions"
}
jsonfilter(){ cat >/dev/null; echo true; }
reset; tries=0; next=0; multi=0
err=0; rx=40; tx=0; now=10
tick(){ now=$((now+3)); tx=$((tx+$1)); err=$((err+$2));sample; }
tick 0 0
tick 15000000 0;tick 15000000 0
[ "$pending:$qmax:$ack" = 14:12:5 ] || exit 11
for n in 1 2 3 4 5 6;do tick 0 0;done
[ ! -f "$dir/actions" ] || exit 12
rx=41;tick 15000000 5;tick 15000000 0
multi=1
for n in 1 2 3 4 5 6;do tick 0 0;done
[ ! -f "$dir/actions" ] || exit 13
multi=0;tick 0 0;tick 0 0
[ "$(cat "$dir/actions")" = status ] || exit 14
echo 41 > "$dev/statistics/rx_packets"
tick 0 0
[ "$(cat "$dir/actions")" = "$(printf 'status\nstatus\ndown\nup')" ] || exit 15
[ "$tries" = 1 ] && [ -s "$dir/incident-1" ] || exit 16
quiet=30;hot=9999;fault=9999
if eligible;then exit 17;fi
next=0;tries=2
if eligible;then exit 18;fi
exit 0
''')
 run('qemu-aarch64','-L',r,r/'bin/busybox','ash',f,cwd=t)
 print('PASS Lab50 wireless load, idle, multi-client, recheck, scoped bounce, rate limits')
