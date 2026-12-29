from pathlib import Path
import sys,hashlib
p=Path(sys.argv[1])
x=p.read_text()
old='\tif (test_and_set_bit(IPS_OFFLOAD_BIT, &ct->status))'
prev='\tif (q10_ppe_defer(ct, nft_in(pkt), nft_out(pkt), tcph))'
declaration_prev='extern bool q10_ppe_defer(struct nf_conn *, const struct net_device *, const struct net_device *, const struct tcphdr *);\n\n'
guard='\t/* Lab32: never let flow offload skip policy routing or proxy marks. */\n\tif (READ_ONCE(pkt->skb->mark) || READ_ONCE(ct->mark))\n\t\tgoto out;\n'
new=prev.replace('tcph))','tcph, pkt->skb->len))')
declaration=declaration_prev.replace('tcphdr *);','tcphdr *, unsigned int);')
x=x.replace(guard,'')
if prev in x:x=x.replace(prev,old).replace(declaration_prev,'')
old_call,old_decl=new,declaration
new=new.replace("pkt->skb->len","pkt->skb->len, pkt->skb, nft_thoff(pkt)")
declaration=declaration.replace("unsigned int);","unsigned int, const struct sk_buff *, unsigned int);")
if old_call in x:x=x.replace(old_call,old).replace(old_decl,'')
if new in x:
 x=x.replace(new,old).replace(declaration,'')
assert hashlib.sha256(x.encode()).hexdigest()=='aff739e58b036e0a30e17a3fa1af170c33d3600ba0abd704bfa4b279a7c8f774'
assert x.count(old)==1
p.write_text(x.replace('struct nft_flow_offload {',declaration+'struct nft_flow_offload {').replace(old,guard+new))

# Pair the per-flow deadline write with a single-load reader. No change
# to the default two-second interval, timeout refresh, or ASSURED logic.
u=p.with_name('nf_conntrack_proto_udp.c')
a='time_after(jiffies, ct->proto.udp.stream_ts)'
b='time_after(jiffies, READ_ONCE(ct->proto.udp.stream_ts))'
text=u.read_text().replace(b,a)
assert hashlib.sha256(text.encode()).hexdigest()=='c74c69876194b4c737a61a5bcbba68b8b9b075d294ac0540c90892d9d2fbfb06'
assert text.count(a)==1
u.write_text(text.replace(a,b))
