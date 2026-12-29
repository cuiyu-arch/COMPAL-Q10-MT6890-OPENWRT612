from pathlib import Path
import hashlib,os,sys,json,gzip,struct,xml.etree.ElementTree as ET,zipfile
src=Path(__file__).resolve().parent
root=src.parents[1]
sys.path.insert(0,str(root/'scripts'))
from mtk_boot import audit_boot_data,align
edition='Lab84'
out=root/'out'/edition.lower()
base=root/'out/lab84'
base_src=root/'port/lab56'
dl=Path.home()/'Downloads'
d=Path(sys.argv[1]).resolve()
assert __debug__ and d.name.startswith(f'Q10_P20_{edition}_Update_')
def h(b):return hashlib.sha256(b).hexdigest()
for line in (d/'SHA256SUMS').read_text().splitlines():
 digest,f=line.split('  ',1);assert h((d/f).read_bytes())==digest
e=ET.parse(d/'flash-update.xml')
assert Path(e.findtext('scatter')).samefile(d/'scatter-update.xml') and Path(e.findtext('dagent')).samefile(d/'DA_Q10_FULL_RECOVERY.bin')
ps=ET.parse(d/'scatter-update.xml').findall('.//partition_index')
assert len(ps)==45 and [p.findtext('partition_name') for p in ps if p.findtext('is_download')=='true']==['boot_a','boot_b','rootfs_a']
layout=json.loads((root/'layouts/compal-cat-q10-nand-v1.json').read_bytes())
for p,v in zip(ps,layout['partitions']):
 assert p.findtext('partition_name')==v['name'] and int(p.findtext('linear_start_addr'),0)==int(p.findtext('physical_start_addr'),0)==v['offset'] and int(p.findtext('partition_size'),0)==v['bytes']
 if p.findtext('is_download')!='true':continue
 b=(d/p.findtext('file_name')).read_bytes()
 assert len(b)<=v['bytes']
 print(v['name'],hex(v['offset']),h(b))
 if v['name'].startswith('boot'):
  assert h(b)==(src/'boot.sha256').read_text().strip()
  a=audit_boot_data(b,v['name'])
  assert a['root_signature_valid_with_embedded_key'] and a['image_signature_valid_with_delegated_key']
  size=struct.unpack_from('<I',b,8)[0];kernel=gzip.decompress(b[2048:2048+size])
  assert kernel==(base/'Image').read_bytes() and b'Linux version 6.12.118-q10-openwrt-nvmex-P20-Lab84 ' in kernel and b'q10-lab84@mt6890' in kernel and b'#Lab84 SMP' in kernel
  dt=(root/'out/lab59/p20-fdt.dtb').read_bytes();t=2048+align(size,2048)+64
  assert b[t:t+len(dt)]==dt
  from fdt import read_fdt
  tree=read_fdt(dt)[0]
  buttons=tree['/q10-buttons']
  assert buttons['compatible']==b'compal,q10-buttons\0'
  assert buttons['reset-gpios']==tree['/pinctrl@10005000']['phandle']+struct.pack('>II',6,1)
  assert buttons['power-pmic']==tree['/spmi@10026000/pmic@4']['phandle']
  assert '/ppe@15100000' in tree and 'compal,med-lab' in tree['/']
  assert b'q10_rx_mem' in kernel and b'q10_ppe_enable' in kernel and b'Q10 PPE: LAN downlink' in kernel
  assert b'Q10 MD1 padding: returned' in kernel and b'Q10 MD1 padding: kept' in kernel
  assert b'q80ee class=' in kernel and b'q80reg pc=' in kernel
  assert b'ct6_retired=' in kernel and b'ct6_drained=' in kernel and b'lab=84 not_ready=' in kernel
  assert tree['/i2c@11c44000/typec@47']['reg']==struct.pack('>I',0x47)
  assert b'Lab56 50E CV verification failed' in kernel and b'soc_50e=%d' in kernel
  assert b'Lab56 built-in RT9467' in kernel and b'Lab56 built-in MTU3 ready' in kernel
  assert b'Lab56 probe supply' in kernel and b'Lab56 xHCI boot bound' in kernel
  assert any(path.startswith('/usb@11201000/xhci0@11200000') for path in tree)
  # Check the initramfs in each signed slot, independent of the build directory.
  import zlib,re
  for magic in re.finditer(b'\x1f\x8b\x08',kernel):
   try: archive=zlib.decompressobj(31).decompress(kernel[magic.start():],8*1024*1024)
   except zlib.error:continue
   if archive.startswith(b'070701') and (base_src/'init').read_bytes() in archive:
    assert b'/lib/q10/mtu3.ko' not in archive and b'/lib/q10/q10_power.ko' not in archive
    break
  else: raise AssertionError('Missing Lab84 initramfs in signed kernel')
  assert 'usb-role-switch' in tree['/usb@11201000']
  assert tree['/i2c@11c44000/charger@5b']['extcon']==tree['/extcon_usb']['phandle']
  assert 'usb-drvbus-gpios' not in tree['/i2c@11c44000/charger@5b']
 else:
  assert h(b)==(src/'rootfs.sha256').read_text().strip()
  assert b==(out/f'{edition}-LuCI.ubi').read_bytes()[:-72]

# Direct power uses the same kernel and the existing unmodified P16 DTB.
direct=(out/'boot-p16/boot.img').read_bytes()
assert h(direct)==(src/'p16boot.sha256').read_text().strip()
audit=audit_boot_data(direct,'boot_a')
assert audit['root_signature_valid_with_embedded_key'] and audit['image_signature_valid_with_delegated_key']
size=struct.unpack_from('<I',direct,8)[0]
assert gzip.decompress(direct[2048:2048+size])==(out/'Image').read_bytes()
dt=(root/'out/lab59/p16-fdt.dtb').read_bytes()
start=2048+align(size,2048)+64
assert direct[start:start+len(dt)]==dt
for slot,kind in [('boot','p20'),('boot-p16','p16')]:
 previous=(root/'out/lab83'/slot/'boot.img').read_bytes()
 size=struct.unpack_from('<I',previous,8)[0]
 offset=2048+align(size,2048)+64
 dt=(root/f'out/lab59/{kind}-fdt.dtb').read_bytes()
 assert previous[offset:offset+len(dt)]==dt
print('PASS both signatures and unchanged normal/direct DTBs')
probe=json.loads((out/'qemu-placement-test.json').read_bytes())
assert probe['passed'] and probe['placement_probe']['original_image_sha256']==h((out/'Image').read_bytes())
assert 'PASS LK return, accounting and all-or-nothing guards' in (out/'lk.log').read_text()
assert 'RXTEST PASS' in (out/'mem84.log').read_text()
assert 'PASS LAB84 ARM probes' in (out/'net-test.log').read_text(errors='replace')
net=(out/'net-test.log').read_text(errors='replace')
compiled=(out/'build.log').read_text(errors='replace')
flows=(out/'flow-test.log').read_text(errors='replace')
for v in (83,84):
 log=(out/f'compare{v}.log').read_text(errors='replace')
 rows=[l for l in log.splitlines() if l.startswith('LAN_AB ')]
 assert len(rows)==12 and 'PASS burst comparison' in log
 for l in rows:
  vals=dict(f.split('=') for f in l.split()[1:])
  assert int(vals['offered'])==int(vals['sent'])+int(vals['drops'])
 for batch in (1,31,64):
  items=[int(l.split('drops=')[1].split()[0]) for l in rows if f'batch={batch} ' in l]
  assert len(items)==(6 if batch==1 else 3)
  print('CAKE comparison',v,'batch',batch,'drops',sum(items))
for event in ('PASS automatic fallback after smart removal','PASS LAB84 SELECT, voice pkts'):
 assert event in flows,event
for event in ('diffserv3 dual-srchost nat nowash no-ack-filter split-gso rtt 100ms',
              'diffserv3 dual-dsthost nonat nowash no-ack-filter split-gso rtt 80ms'):
 assert event in net,event
for event in ('PASS Lab83 two Wi-Fi traces','PASS drained Wi-Fi burst','PASS Lab82 Wi-Fi decisions and Lab84 upload guard',
              'PASS duplex loss recovery, high RTT brake',
              'PASS spare duplex bandwidth, no cuts on shallow 30 ms queue'):
 assert event in compiled,event
for event in ('limit 384p flows 256 quantum 1514 target 4ms interval 100ms memory_limit 2Mb ecn drop_batch 16','PASS LAN byte and memory guards','PASS Lab84 seed and 32 ms byte guard','PASS 8 MiB memory ceiling','PASS CAKE memory drop counter','PASS CAKE pre-drop payload and pure ACK counters, memory-only resize',
              'PASS Wi-Fi netlink handle 554: parent 55:3','PASS per-direction AMBR threshold and seed','ar_ul_cap=300000 ar_source=1',
              'PASS automatic download growth and backoff','PASS device history rows',
              'PASS packets through both CAKE roots','PASS CAKE, Wi-Fi, IFB, redial, ownership, cleanup'):
 assert event in net,event
for event in ('PASS upload memory grows on measured pressure','PASS ACK-rich upload recognized','PASS wire backlog revokes ACK allowance',
              'PASS Wi-Fi relief','PASS ACK-only, unrelated Wi-Fi','PASS 147149 -> 147149 guard=1','PASS reject AMBR below 300 Mbps per direction before rounding',
              'PASS light interactive traffic recovery','LAB83_REJECTS_LAB84_OK','P20 READBACK OK',
              'PASS Lab79 original replay','PASS Lab84 fewer cuts on Lab79 inputs',
              'PASS bounded DL probe','PASS severe joint queue','PASS guard archive unblocks health checks',
              'PASS ARM BusyBox accepts only bounded EE registers','PASS single and duplex UL pressure recovery','PASS excessive radio delay guard','PASS no halving on startup','PASS Lab84 ramp','PASS Lab81 USB decisions and Lab84 no startup halving','PASS 50000 rate-bound checks'):
 assert event in compiled,event
print('PASS Lab84 ARM forwarding, controller, AMBR and rootfs verification logs')
exe=f'Q10Pack-P20-{edition}.exe'
files={exe:(root/'out/q10pack'/exe).read_bytes(),f'Q10-P20-{edition}-说明.txt':(src/'说明.txt').read_text(encoding='utf8').replace('\n','\r\n').encode('utf-8-sig')}
files[f'Q10-P20-{edition}-LuCI.ubi']=(out/f'{edition}-LuCI.ubi').read_bytes()
files[f'Q10-P20-{edition}-SHA256SUMS.txt']=''.join(h(b)+'  '+n+'\n' for n,b in files.items()).encode()
if '--check' in sys.argv:
 print('Package test passed')
 sys.exit()
for n,b in files.items():
 f=dl/n
 if not f.exists():
  with f.open('xb') as fp: fp.write(b)
 assert f.read_bytes()==b
 print(f,len(b),h(b))
