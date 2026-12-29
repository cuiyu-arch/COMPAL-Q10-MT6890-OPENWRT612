"""Run shipped watch policy with a fake proc, UCI and monotonic clock."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory
with TemporaryDirectory() as d:
 t=Path(d)
 text=Path(__file__).with_name('q10-qdma-flow').read_text()
 text=text.replace('/tmp/',d+'/').replace('/var/run/',d+'/').replace('/proc/',d+'/')
 text=text.replace('set -u','''set -u
id() { echo 0; }
uci() { echo 0; }
logger() { :; }
''').replace('printf stop > "$proc"','echo stop >> "'+d+'/trace"')
 sh=t/'watch';sh.write_text(text)
 (t/'q10_ppe_status').write_text('wan_channel=2 ok\nstage=4 x binding_enabled=1\n')
 (t/'q10-ppe-mode').write_text('active')
 proc=t/'q10_qdma_flow'; history=t/'q10-qdma-last';hold=t/'q10-qdma-hold';lease=t/'q10-qdma-auto'
 def status(wait=0,dirty=0,n=3,busy=0):
  proc.write_text(f"""enabled=0 observing=0 pinned=0 reason=mdma-progress-after-submit channel=2 flows=3
automatic=1 selected=3 published_total=3 retired_total={n}
resident=1 renewals=0 dirty={dirty} quiet_failed={wait} quiet_polls=32
recovery_wait={wait} held_slots={3-n} retry_count=6 retry_ms=0 recovered=1 identity_lost=0 simulated_ms=0
mdma_start=3025 mdma_end=3042 qdma_idle=1 ppe0_busy={busy}
""")
 def tick(now):
  (t/'uptime').write_text(str(now)+'.00 1.00\n')
  run(['sh',str(sh),'watch'],check=True)
 lease.write_text('0 0 0 2 manual 100 0\n')
 status(1,n=0,busy=1);tick(101);tick(115)
 assert not hold.exists() and lease.exists() and not (t/'trace').exists()
 status();tick(116)
 assert proc.read_text()=='resident 2 0' and 'retired_total=3' in history.read_text()
 assert lease.read_text().split()[1]=='1'
 print('PASS busy -> safe resident rearm once')
 status(n=2);tick(117);tick(120)
 assert hold.read_text().strip()=='unsafe_cleanup' and not lease.exists()
 hold.unlink();lease.write_text('0 0 123 2 manual 120 0\n')
 status(dirty=1);tick(124)
 assert hold.read_text().strip()=='unsafe_cleanup' and not lease.exists()
 print('PASS incomplete and dirty blocked')
 hold.unlink();lease.write_text('0 2 125 2 manual 124 0\n')
 status();tick(126)
 assert hold.read_text().strip()=='retry_limit' and not lease.exists()
 print('PASS retry ceiling')
 hold.unlink();lease.write_text('160 0 0 2 trial 100 0\n')
 status(1,n=0);tick(159);tick(160)
 assert not lease.exists() and not hold.exists() and not proc.read_text().startswith('auto')
 print('PASS no lease extension')
 def pause(now):
  (t/'q10-ppe-mode').write_text('no_rx')
  lease.write_text(f'0 0 0 2 manual {now-1} 0\n')
  status()
  proc.write_text(proc.read_text().replace('enabled=0','enabled=1'))
  tick(now)
  assert lease.read_text().split()[4]=='paused'
  status()
  proc.write_text(proc.read_text().replace('mdma-progress-after-submit','stopped'))
 pause(200);tick(220)
 (t/'q10-ppe-mode').write_text('starting');tick(230)
 assert 'enabled=0' in proc.read_text()
 (t/'q10-ppe-mode').write_text('active');tick(233)
 assert proc.read_text()=='resident 2 0' and lease.read_text().split()[4]=='manual'
 pause(240);tick(330)
 assert not lease.exists()
 pause(340)
 (t/'q10-ppe-mode').write_text('active')
 (t/'q10_ppe_status').write_text('wan_channel=3 ok\nstage=4 x binding_enabled=1\n')
 tick(370)
 assert not lease.exists() and 'enabled=0' in proc.read_text()
 print('PASS manual no_rx recovery, deadline and channel change')
 sh.write_text(sh.read_text().replace('uci() { echo 0; }','uci() { echo 2; }'))
 lease.write_text('0 0 0 3 manual 370 0\n')
 status()
 proc.write_text(proc.read_text().replace('enabled=0','enabled=1'))
 count=(t/'trace').read_text().count('stop')
 tick(375)
 assert not lease.exists() and (t/'trace').read_text().count('stop')==count+1
 status();tick(380)
 assert 'enabled=0' in proc.read_text() and not lease.exists()
 assert run(['sh',str(sh),'resident'],capture_output=True).returncode!=0
 print('PASS hybrid cancels resident and refuses rearm')
