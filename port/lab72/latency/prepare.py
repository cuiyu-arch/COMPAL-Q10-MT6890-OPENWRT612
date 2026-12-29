"""Prepare a hotfix only for verified 72.2 systems, retaining the old package."""
from pathlib import Path
import hashlib
here=Path(__file__).resolve().parent
out=here.parents[2]/'out/lab72'
dst=out/'live7'
old=out/'live'
def h(b):return hashlib.sha256(b).hexdigest()
def data(name):
 return (old/name).read_bytes()
prior=h(data('q10_qdma_flow.ko'))
fresh=h((dst/'q10_qdma_flow.ko').read_bytes())
assert prior=='91aa3180fcf294766ab020a4a0401085c9100b9ae9d80939e557cbf2f335c4de'
assert fresh=='74ab80d82186702ccfa2d354f5624077586308652c2990f6beeaa50e0bcab944'
raw=data('q10-ppe.lua')
assert h(raw)=='ed2bd2c349c7607ae2a8d0f31301a46614c164be532bde778248951bb5388d84'
lua=raw.replace(b'cache_post cache_injected cache_rechecks',b'''cache_post cache_injected cache_rechecks
 deferred outstanding reaped_next reaped_timer reaped_stop lag_max_ns quick_poll favor_small profile_wait
 wait_samples q_ns m_ns submit_ns q_max_ns m_max_ns over_10us q_short q_slow m_short m_slow
 fast_ack fast_udp fast_dns fast_limited retire_waits retire_resumed retire_timeout
 hash_buckets live_bindings peak_bindings alloc_miss collisions detail_limit''')
assert lua!=raw
(dst/'q10-ppe.lua').write_bytes(lua)
s=(here.parent/'live_install.sh').read_text()
repl={
 '72.2':'72.7','/tmp/q10-72-91aa3180fc':'/tmp/q10-72-'+fresh[:10],
 'backup-lab72-20261228':'backup-lab72-2-before-72-7',
 'new='+prior:'new='+fresh,
 'orig=3f25f023afdee3c2e185cf0b9926c39d264223e82f1ed17cdfd05bc12cabd95c':'orig='+prior,
 '5d159b6c779b52f602515dc5090258961ce43f908ca3bee64db97e6731e120a4':h(data('q10-qdma-flow')),
 '4e18ff1f697d2c59cb5e28785afed31ba37b0cb7f83e27a983f9c733d7f7825e':h(raw),
 'ok "$src/q10-ppe.lua" '+h(raw):'ok "$src/q10-ppe.lua" '+h(lua),
 "'\"cache_rechecks\"'":"'\"reaped_next\"'",
 'grep -q \' dirty=0':'''grep -q '^deferred=.* outstanding=0 ' /proc/q10_qdma_flow
grep -q ' dirty=0''',
 'echo "installed; backup=$bak"':'echo "installed, backup=$bak"'}
for k,v in repl.items():
 assert k in s,k
 s=s.replace(k,v)
s='\n'.join(x for x in s.split('\n') if '"$src/q10-qdma-flow"' not in x and 'replace_one "$bak/q10-qdma-flow"' not in x)
web='/www/luci-static/resources/view/q10/'
for name,pairs in [('flow.js',[
 ('自动加速最多 4 条持续上传的 IPv4 TCP 443 连接。','持续上传的 IPv4 TCP 443 连接按需建表。哈希冲突时该连接走软件。优先转发下载确认包及符合条件的双向 UDP 小包。')]),
 ('ppe.js',[("      ['上行清理状态',", """      ['上行在用表项 / 同时在用峰值',[u.live_bindings,u.peak_bindings].map(label).join(' / ')],
      ['哈希冲突报文 / 内存分配失败',[u.collisions,u.alloc_miss].map(label).join(' / ')],
      ['后续包 / 定时器 / 停止时确认',[u.reaped_next,u.reaped_timer,u.reaped_stop].map(label).join(' / ')],
      ['本地优先包（下载 ACK / 双向 UDP / DNS）',[u.fast_ack,u.fast_udp,u.fast_dns].map(label).join(' / ')],
      ['清理复查 / 恢复 / 超时',[u.retire_waits,u.retire_resumed,u.retire_timeout].map(label).join(' / ')],
      ['上行清理状态',""")])]:
 orig=(out/'views'/name).read_bytes()
 new=orig.decode()
 for a,b in pairs:
  assert new.count(a)==1
  new=new.replace(a,b)
 blob=new.encode()
 (dst/name).write_bytes(blob)
 def insert(key,cmd):
  global s
  assert s.count(key)==1
  s=s.replace(key,cmd+'\n'+key)
 insert('mkdir -m 700 "$bak"',f'ok {web}{name} {h(orig)}\nok "$src/{name}" {h(blob)}')
 insert('(cd "$bak"; sha256sum',f'cp -p {web}{name} "$bak/"')
 insert('    sync\n}',f'    replace_one "$bak/{name}" {web}{name} 644')
 insert('trap - EXIT\nsha256sum',f'replace_one "$src/{name}" {web}{name} 644\nok {web}{name} {h(blob)}\nsync')
s=s.replace('SHA256SUMS q10-qdma-flow q10-ppe.lua >','SHA256SUMS q10-qdma-flow q10-ppe.lua flow.js ppe.js >')
(dst/'install.sh').write_bytes(s.encode())
print('Lab72.7',fresh,h(lua))
