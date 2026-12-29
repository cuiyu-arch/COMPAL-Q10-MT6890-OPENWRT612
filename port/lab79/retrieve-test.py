"""Exercise the actual Lab79 initcall on ARM virt with fabricated LK v3 input."""
import struct, subprocess as sub, re, os
from pathlib import Path
os.chdir(Path(__file__).resolve().parents[2]/'out/lab79')
d=Path('lk-test')
d.mkdir(exist_ok=True)
q=['qemu-system-aarch64','-machine','virt,gic-version=3','-accel','tcg','-cpu','cortex-a55','-smp','4','-m','1024',
   '-nodefaults','-no-user-config','-display','none','-monitor','none','-serial','stdio','-nic','none','-no-reboot',
   '-kernel','placement-loader-hint.bin','-initrd',str(d/'lk.cpio.gz'),
   '-append','console=ttyAMA0,115200 rdinit=/lkcheck loglevel=7 panic=-1']
script=Path('rx-test/initrd/lkcheck')
script.write_text("""#!/bin/sh
export PATH=/usr/bin:/bin:/sbin:/usr/libexec
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
grep '^MemTotal:' /proc/meminfo
head -c 15000 /proc/ccci_dump |grep -E 'md_num:|MemStart|md1 chk|both lk|lk_info_|smem layout|env prepare|AP  <-->' 
echo LKTEST_DONE
poweroff -f
""")
script.chmod(0o755)
with (d/'lk.cpio.gz').open('wb') as fp:
    sub.run(['bash','-ec','set -o pipefail; find . -print0|cpio -o --null -H newc --owner=0:0 2>/dev/null|gzip -1'],
            cwd=script.parent,stdout=fp,check=True)
script.unlink()
sub.run(q+['-machine',f'dumpdtb={d}/base.dtb'],check=True)

def case(name,expected):
    dt=d/(name+'.dtb')
    dt.write_bytes((d/'base.dtb').read_bytes())
    def put(path,prop,*args,t='x'):
        sub.run(['fdtput','-p','-t',t,str(dt),path,prop,*[format(x,'x') if isinstance(x,int) else x for x in args]],check=True)
    put('/','compatible','linux,dummy-virt','mediatek,evb6890v1_64_cpe_nand','mediatek,mt6890',t='s')
    put('/','compal,med-lab',1)
    r='/reserved-memory'
    put(r,'#address-cells',2)
    put(r,'#size-cells',2)
    put(r,'ranges')
    node=r+'/mblock-16-md1rom'
    put(node,'compatible','mediatek,md1rom',t='s')
    put(node,'reg',0,0x6e000000,0,0x10000000)
    if name=='layout':
        put(node,'reusable')
    if name=='last-page':
        put(r+'/gap','reg',0,0x779ff000,0,4096)
        put(r+'/gap','no-map')
    if name=='overlap':
        put(r+'/other','reg',0,0x779ff000,0,4096)
    put(r+'/lk','reg',0,0x7fd20000,0,65536)
    put(r+'/smem','reg',0,0x7e000000,0,0x500000)
    put('/modem','compatible','mediatek,mddriver',t='s')
    lk=struct.pack('<Q9I4x',0x7fd20000,0x9b0,0,3,18,int(name!='load'),0,0,0,0)
    put('/modem','ccci,modem_info_v2',*lk,t='bx')
    def word(n): return struct.pack('<I',n)
    tags=[('hdr_count',word(1)),('hdr_tbl_inf',struct.pack('<QI4BII',0x6e000000,0x10000000,0,0,24,1,0,0)),
          ('md1_chk',bytes(188)),('smem_layout',struct.pack('<Q8I',0x7e000000,0,0x500000,0x500000,0,0x500000,0,0x500000,0)),
          ('free_in_kernel',word(int(name!='disabled'))),('retrieve_num',word(3)),
          ('retrieve0',struct.pack('<QQ',0x79ae0000,0x1a70000)),
          ('retrieve1',struct.pack('<QQ',0x70520000,0x2e0000)),
          ('retrieve2',struct.pack('<QQ',0x77920000+(4096 if name=='address' else 0),0xe0000))]
    if name=='duplicate': tags.append(tags[-1])
    if name=='missing': tags.pop()
    if name=='oversize': tags[-1]=('retrieve2',tags[-1][1]+word(0))
    if name=='short': tags[-1]=('retrieve2',tags[-1][1][:-4])
    if name=='count': tags[5]=('retrieve_num',word(4))
    while len(tags)<18: tags.append(('filler%d'%len(tags),word(0)))
    data=bytearray()
    for i,(tag,payload) in enumerate(tags):
        pos=len(data)+76
        data+=struct.pack('<64sIII',tag.encode(),pos,len(payload),pos+len(payload) if i<17 else 0)+payload
    assert len(data)<=0x9b0
    blob=d/(name+'.bin')
    blob.write_bytes(data.ljust(0x9b0,b'\0'))
    log=d/(name+'.log')
    with log.open('wb') as fp:
        sub.run(q+['-dtb',str(dt),'-device',f'loader,file={blob},addr=0x7fd20000,force-raw=on'],stdout=fp,stderr=sub.STDOUT,timeout=55,check=True)
    s=log.read_text(errors='replace')
    assert 'LKTEST_DONE' in s and not re.search('Kernel panic|BUG:|Oops:|WARNING: CPU:|Unable to handle kernel',s),name
    lines=re.findall('Q10 MD1 padding: (.*)',s)
    total=int(re.search(r'MemTotal:\s+(\d+)',s)[1])
    print(name,total,lines,flush=True)
    assert lines==[expected],name
    return total
base=case('disabled','kept (tags)')
assert case('match','returned 30912 KiB')==base+30912
for name in ['address','missing','count','duplicate','short','oversize']:
    assert case(name,'kept (tags)')==base
assert case('load','kept (LK)')==base
assert case('layout','kept (layout)')==base
assert case('overlap','kept (overlap)')==base
assert abs(case('last-page','kept (pages)')-base)<=4
print('PASS LK return, accounting and all-or-nothing guards')
