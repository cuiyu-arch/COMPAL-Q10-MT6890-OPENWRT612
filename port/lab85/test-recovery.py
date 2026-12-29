"""Replay Lab41's CCCI state transitions in a fake filesystem. No device I/O."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess, sys

src = Path(sys.argv[1])/'usr/libexec'
base = (src/'q10-md-recover').read_text()
assert 'PROTECTED' not in base and 'q10-cell/' not in base
assert '/sbin/reboot' in base and 'reboot -f' not in base
watch = (src/'q10-fsd-watch').read_text()
assert 'sha256sum -c PROTECTED.SHA256SUMS' in watch
assert watch.index('integrity-failed') < watch.index('chroot "$R"')
assert (src.parent.parent/'etc/init.d/q10-services').read_text().count('/usr/libexec/q10-md-recover') == 1

boot = [(55,4),(70,4)]
crash = boot + [(4868,5),(4885,2),(4886,3),(4928,5),(4957,5),(4958,5)]
cases = {
 'late': (boot+[(960,5),(976,5),(977,7),(983,4),(986,4)], ['down cellular6','down cellular','up cellular','up cellular6']),
 'lab41': (crash, ['reboot']),
 'boot_failure': ([(0,0),(40,5),(300,5)], []),
 'guard': (crash, []), 'optout': (crash, []), 'upgrade': (crash, []),
 'flash': (crash, []), 'no_fsd': (crash, []),
 'too_early': (crash[:-1], []),
 'no_sim': (boot + [(600,4),(7200,4)], []),
 'handshake': (crash[:-1]+[(4958,3)], []),
 'recovered': (crash[:-1]+[(4958,4),(4971,4),(4988,4)], ['down cellular6','down cellular','up cellular','up cellular6']),
 'disabled': (crash[:-1]+[(4958,4),(4971,4)], []),
 'rearm': (boot+[(21656,4)], []),
}
for case,(states,expected) in cases.items():
 with TemporaryDirectory() as tmp:
  d=Path(tmp)
  for path in ('etc/q10','sys/kernel/ccci','tmp/q10','proc','var/lock'):
   (d/path).mkdir(parents=True)
  guard=d/'etc/q10/md-reboot.used'
  if case in ('guard','rearm'):guard.write_text('previous\n')
  if case=='optout':(d/'etc/q10/no-md-reboot').touch()
  if case=='upgrade':(d/'tmp/q10-update/lock').mkdir(parents=True)
  (d/'tmp/q10/modem-timeline').write_text('4886.03 fsd integrity-failed attempt=1\n')
  (d/'proc/q10_ppe_status').write_text('ppe_ip_bytes=79831 ident=1234 stage=4 wi=oops\n')
  (d/'proc/q10_rx_mem').write_text('head_map_fail=0 frag_map_fail=4\n')
  body=base.replace('/sbin/reboot','mock_restart').replace('/usr/sbin/q10-data','mock_data')
  for path in ['/tmp/','/var/','/proc/','/sys/','/etc/']:
   body=body.replace(path,tmp+path)
  assert '/sbin/' not in body
  body=body.replace('while sleep "$delay"','while next_state')
  mocks=r'''
log(){ echo "$*" >>events; }
sync(){ :; }
mock_restart(){ log reboot; }
logger(){ :; }
mock_data(){ [ "$case" != disabled ]; }
ifdown(){ log down "$1"; }
ifup(){ log up "$1"; }
uci(){ case "$3" in network.cellular.proto) echo q10cell;; esac; }
pidof(){
 case "$1" in
  ccci_mdinit|ccci_fsd) [ "$case" != no_fsd ];;
  nandwrite) [ "$case" = flash ];;
  *) return 1;;
 esac
}
dmesg(){
 echo '[ 1.22] [ccci1/fsm]fatal error code 1,2,3 = [0x0000001D, 0xdead, 0xbeef]'
 echo 'other private data'
 echo '[   974.79] [ccci1/fsm]brief_info: core_name = MCU_core5 private'
 if [ "$now" -ge 974 ];then
  echo '[  974.798069] [ccci1/fsm]q80ee class=1 type=0033 code=0000001D/00001234/00005678'
  echo '[  974.798081] [ccci1/fsm]q80reg pc=00000042 addr=00000000 lr=12345678 cause=00000001 status=0000002F'
  echo '[  974.798087] [ccci1/fsm]q80reg pc=private'
 fi
}
sleep(){ :; }
next_state(){
 read -r t s || return 1
 echo "md1:$s | md2:n/a" >sys/kernel/ccci/boot
 echo "$t.00 99" >proc/uptime
}
'''
  (d/'events').touch()
  script='case='+case+'\n'+mocks+body
  result=subprocess.run(['sh','-c',script],input=''.join('%s %s\n'%v for v in states),
                        cwd=d,text=True,capture_output=True,timeout=5)
  events=(d/'events').read_text().splitlines()
  assert result.returncode==0 and expected==events,(case,events,result.stderr)
  if case=='lab41':
   assert guard.read_bytes()==b'' and not (d/'etc/q10/md-last-failure').exists()
   data=(d/'tmp/q10/md-last').read_text()
   assert '0x0000001D' in data and 'dead' not in data and 'private' not in data and 'integrity-failed' in data
  if case in ('lab41','late','too_early'):
   info=(d/'tmp/q10/md-last').read_text()
   assert 'q80ee class=1 type=0033 code=0000001D' in info and 'q80reg pc=00000042' in info,info
   assert 'frag_map_fail=4' in info and 'ppe_ip_bytes=79831' in info
   assert 'ident=' not in info and 'private' not in info
   assert (d/'tmp/q10/md-exception').exists()
   if case=='late':assert not guard.exists() and 'sample=960' in info
  if case=='rearm':assert not guard.exists() and not (d/'etc/q10/md-last-failure').exists()
  if case=='guard':assert guard.read_text()=='previous\n'
  print("PASS",case)

# Test the production boundary before other driver/link health checks.
# No kernel enable calls or network commands are present in this fragment.
gate=(src/'q10-ppe-control').read_text()
a=gate.index(' if [ -e /tmp/q10/md-exception ]')
b=gate.index(' if ! grep',a)
with TemporaryDirectory() as tmp:
 d=Path(tmp)
 (d/'tmp/q10').mkdir(parents=True)
 (d/'etc/q10').mkdir(parents=True)
 code=gate[a:b].replace('/tmp/q10/',tmp+'/tmp/q10/').replace('/etc/q10/',tmp+'/etc/q10/')
 script='''set -eu
 pause(){ result="$1"; }
 fault(){ latch="$1";pause "$1"; }
 tick(){
 '''+code+'''
 result=health_checks
 }
 latch=
 touch etc/q10/md-reboot.used
 tick; test "$result" = modem; test -z "$latch"
 latch=crash
 tick; test "$result" = modem; test "$latch" = crash
 rm etc/q10/md-reboot.used
 tick; test "$result" = health_checks; test "$latch" = crash
 latch=
 tick; test "$result" = health_checks; test -z "$latch"
 touch tmp/q10/md-exception
 tick; test "$result" = modem
 '''
 subprocess.run(['sh','-c',script],cwd=d,check=True)
 assert 'if [ -n "$latch" ];then pause "$latch";return;fi' in gate[b:]
 print('PASS empty reboot guard unblocks health checks, same-boot and crash protections preserved')

# Run the strict numeric filter with the actual ARM BusyBox applets.
root=Path(sys.argv[1]).resolve()
box=['qemu-aarch64','-L',str(root),str(root/'bin/busybox')]
expr=next(l for l in base.splitlines() if 'grep -E' in l and 'q80ee' in l).split("'")[1]
examples=[l.split("'")[1] for l in mocks.splitlines() if 'echo ' in l and 'q80' in l]
accepted=subprocess.check_output(box+['grep','-E',expr],input='\n'.join(examples)+'\n',text=True)
assert accepted.splitlines()==examples[:2]
print('PASS ARM BusyBox accepts only bounded EE registers')
