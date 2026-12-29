"""Run the shipping shell code on isolated fake sysfs, CPU counters, and CoreMark."""
import subprocess,tempfile,json
from pathlib import Path
with tempfile.TemporaryDirectory() as td:
 t=Path(td)
 x=Path('q10-bench').read_text().replace('/tmp/q10',td).replace('/usr/lib/q10/.coremark-P20-Lab56',td+'/store').replace('/usr/bin/coremark',td+'/mock').replace('/sys/',td+'/sys/').replace('/proc/',td+'/proc/')
 def w(p,v):
  f=t/p;f.parent.mkdir(exist_ok=True,parents=True);f.write_text(v)
 for z in range(2):w('sys/class/thermal/thermal_zone%d/temp'%z,'30500\n')
 port='sys/bus/i2c/devices/4-005b/q10_power/port'
 w(port,'ready=1\nbusy=0\nlimit_error=0\nauto_limit=0\n')
 w('dvfs-status','ready\n')
 w('sys/module/q10_dvfs/parameters/ready','Y\n')
 w('sys/module/q10_dvfs/parameters/error','0\n')
 w('sys/devices/system/cpu/cpufreq/policy0/scaling_driver','q10-mcupm\n')
 w('proc/loadavg','1.95 1.63 1.30 1/40 21\n')
 assert '/proc/loadavg' not in Path('q10-bench').read_text()
 w('proc/stat','cpu 10 0 0 0 0 0 0 0\n')
 w('mock','''#!/bin/sh
echo x >>calls
echo 'Parallel PThreads : 4'
for a in 0 1 2 3;do echo "[$a]crcfinal test";done
echo 'Correct operation validated'
echo 'Total time : 12.5'
echo 'CoreMark 1.0 : 24222.30 test 4:PThreads'
''')
 (t/'mock').chmod(0o755)
 def run(*args):
  hook='''sleep() {
   echo "$1" >>waits
   cat coremark.json >>progress
   nr=$(wc -l < waits)
   if [ "$nr" -gt 30 ];then exit 99;fi
   if [ "$nr" = 7 ];then echo busy=1 >sys/bus/i2c/devices/4-005b/q10_power/port;fi
   if [ "$nr" = 8 ];then echo busy=0 >sys/bus/i2c/devices/4-005b/q10_power/port;fi
   if [ "$nr" -lt 4 ];then busy=$((nr*100));else busy=400; fi
   echo "cpu $busy 0 0 $((nr*200)) 0 0 0 0" >proc/stat
  }
  sync() { :; }
  logger() { :; }
'''
  return subprocess.run(['sh','-s','--',*args],input=hook+x,cwd=t,text=True,capture_output=True,check=True).stdout
 assert json.loads(run('bench_run'))['state']=='pending'
 # Start with two valid windows. Every rejected window must reset good.
 quiet=x[x.index('quiet() {'):x.index('ready() {')]
 def check(allow):
  rc=subprocess.run(['sh','-s'],input=quiet+'\nquiet\n',cwd=t,text=True).returncode
  assert rc==int(not allow),rc
 check(True)
 (t/port).unlink()
 check(False)
 for state in ('ready=1','busy=1','busy=','busy=0\nbusy=1','busy=0\ntrial_s=4'):
  w(port,state+'\n')
  check(False)
 w(port,'busy=0\ntrial_s=0\n')
 check(True)
 w(port,'busy=0\n')
 for f,bad,ok in [('sys/class/thermal/thermal_zone1/temp','50000','30500')]:
  w(f,bad+'\n')
  check(False)
  w(f,ok+'\n')
  check(True)
 run('auto')
 assert (t/'waits').read_text().splitlines()==['180']+['15']*9
 print('PASS CoreMark current port without trial_s, busy reset, missing, thermal and load checks')
 progress=[json.loads(row) for row in (t/'progress').read_text().splitlines()]
 assert progress[0]['reason']=='boot' and progress[2]['reason']=='cpu'
 assert any(v.get('reason')=='power' for v in progress)
 assert progress[-1]['windows']==2
 print('PASS Lab56 real idle windows override high historical load, progress and interlocks')
 assert len((t/'calls').read_text().splitlines())==2
 assert json.loads(run('bench'))['score']==24222.30
 (t/'coremark.json').unlink()
 run('auto')
 assert json.loads(run('bench_run'))['score']==24222.30
 assert len((t/'calls').read_text().splitlines())==2
 w('store','{"state":"failed"}\n')
 (t/'coremark.json').unlink()
 run('auto')
 assert json.loads(run('bench'))['state']=='failed'
 assert len((t/'calls').read_text().splitlines())==2
 print('CoreMark idle gating, reboot cache, bench_run and failure lockout OK')

 w('store','{"state":"interrupted"}\n')
 run('auto')
 assert json.loads(run('bench'))['state']=='interrupted'
 (t/'store').unlink()
 w('dvfs-status','recovery\n')
 run('auto')
 assert json.loads(run('bench'))['state']=='paused' and not (t/'store').exists()
 assert len((t/'calls').read_text().splitlines())==2
 w('dvfs-status','ready\n')
 w('mock','#!/bin/sh\nexit 124\n')
 run('auto')
 assert json.loads(run('bench'))==dict(state='failed',reason='timeout')
 logs=Path('../../out/lab56').resolve()
 if (logs/'bench-0.log').exists():
  (t/'store').unlink()
  w('mock','#!/bin/sh\ncat "' + str(logs) + '/bench-$1.log"\n')
  run('auto')
  assert json.loads(run('bench'))['state']=='done'
 print('CoreMark paused, interrupted and timeout handling OK')
