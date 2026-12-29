"""Install the same SIM1 RPC handler in the shared source tree."""
from pathlib import Path
import hashlib,sys
root=Path(sys.argv[1])
base=root
def install(path, digest, edits):
    original=(base/path).read_bytes()
    assert hashlib.sha256(original).hexdigest()==digest
    source=original.decode()
    for old,new in edits:
        assert source.count(old)==1,(path,old)
        source=source.replace(old,new)
    p=root/path
    if p.read_bytes()!=source.encode():
        assert p.read_bytes()==original
        p.write_text(source)
src=Path(__file__).parent
hook="void get_dtsi_eint_node(int md_id)"
needle="\n}\n\nint get_eint_attr_DTSVal("
entry="\t\tif (!(strncmp(name,\n\t\t\teint_node_prop.name[i].node_name, name_len))) {"
ret="\t\t\tif (sim_value >= 0)\n\t\t\t\treturn 0;"
install('drivers/misc/mediatek/eccci/port/port_rpc.c',
        'd3f0ecf2211c45b7f6435934ec58dbaf0043f79ec9a1c82d4e2ef277074af706',[
    (hook,(src/'q86-sim.inc').read_text()+'\n'+hook),
    (needle,'\n\tq86_init_sim1(md_id);'+needle),
    (entry,'\t\tif (!i && q86_sim1_loaded && !q86_sim1_name(name, name_len))\n\t\t\tcontinue;\n'+entry),
    (ret,"""			if (sim_value >= 0) {
				if (!i && q86_sim1_loaded)
					set_bit(type, &q86_sim1_requests);
				return 0;
			}""")])
print('PASS isolated CCCI delta')
