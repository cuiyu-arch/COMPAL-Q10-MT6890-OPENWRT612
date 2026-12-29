"""Copy stock MT6330 SIM1 EINT data outside the live SPMI device bus."""
from pathlib import Path
import struct,sys,subprocess,shutil
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'scripts'))
from fdt import read_fdt

parent='/q10-modem-data'
node=parent+'/md1_sim1_hot_plug_eint'
source='/spmi@10026000/md1_sim1_hot_plug_eint'
def stock():
    original=read_fdt(Path('device-tree/q10-stock.dtb').read_bytes())[0]
    obj=original[source].copy()
    obj.pop('phandle')  # local to stock tree, not referenced here
    fields={'interrupts':8,'debounce':100000,'dedicated':0,'src_pin':1,'sockettype':0}
    assert obj==dict({k:struct.pack('>II',0,v) for k,v in fields.items()},
        compatible=b'mediatek,md1_sim1_hot_plug_eint-eint\0',status=b'okay\0')
    return obj

def verify(base,data):
    old=read_fdt(base)[0]
    new=read_fdt(data)[0]
    assert not new.pop(parent)
    assert new.pop(node)==stock()
    assert new==old
    assert old['/gpio_usage_mapping']['GPIO_SIM1_HOT_PLUG']==old['/pinctrl@10005000']['phandle']+struct.pack('>II',83,0)
    assert old['/spmi@10026000/pmic@4']['compatible']==b'compal,q10-mt6330-rf\0'
    print('PASS only stock SIM1 EINT metadata added')

if __name__=='__main__':
    for variant in ['p20','p16']:
        name=variant+'-fdt.dtb'
        prev=Path('out/lab59')/name
        dest=Path('out/lab86')/name
        shutil.copyfile(prev,dest)
        subprocess.run(['fdtput','-p','-c',dest,node],check=True)
        for key,v in stock().items():
            subprocess.run(['fdtput','-t','bx',dest,node,key,*[format(x,'x') for x in v]],check=True)
        verify(prev.read_bytes(),dest.read_bytes())
