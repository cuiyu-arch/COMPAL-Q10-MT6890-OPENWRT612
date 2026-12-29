"""Inherit Lab74 forwarding and both power variants. Only bump PPE ABI."""
from pathlib import Path
import sys

tree = Path(sys.argv[1])
path = tree / 'drivers/net/q10ppe/q10-init.inc'
assert 'q->handle == 0x74020000' in (tree/'net/netfilter/nf_flow_table_ip.c').read_text()
source = path.read_text().replace('lab=74 not_ready=', 'lab=75 not_ready=')
assert source.count('lab=75 not_ready=') == 1
path.write_text(source)
