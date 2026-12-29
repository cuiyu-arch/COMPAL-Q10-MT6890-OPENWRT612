"""Apply the Lab70 overlay to the verified Lab69 root tree."""
from pathlib import Path
import sys

r = Path(sys.argv[1])
src = Path(__file__).parent
old = '6.12.118-q10-openwrt-nvmex-P20-Lab69'
abi = old[:-2]+'70'

def edit(name, *pairs):
    p = r/name
    data = p.read_text()
    for a,b in pairs:
        assert a in data, (name,a)
        data = data.replace(a,b)
    p.write_text(data)

for f in ('q10-modem-ram-start','q10-modem-ram-setup','q10-provision','q10-usb-up',
          'q10-modem-devices-bind','q10-wifi-cell-up','q10-modem-pmic-probe',
          'q10-modem-probe','q10-wifi-probe'):
    edit('usr/sbin/'+f, ('nvmex-P20-Lab69','nvmex-P20-Lab70'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):
    edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):
    assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):
    edit(f,('system_lab Lab69','system_lab Lab70'))
edit('usr/libexec/q10-ppe-control',('"$lab" != 69','"$lab" != 70'))
fields = ('meter_epoch mdma2_bytes mdma3_bytes candidates qualified probation duplicate '
          'expired evicted ct_reject slot_reject full_waits full_bypass max_wait_ms '
          'ct_gone idle_retired max_gone_gap_ms max_retire_us')
edit('usr/lib/q10/q10-ppe.lua', ('r.lab==69','r.lab==70'),
     ('fault_mdma_before submitted', fields+'\n fault_mdma_before submitted'))
edit('usr/libexec/q10-flow',
     ('retired_total|published_total|renewals','retired_total|published_total|renewals|candidates|qualified|full_waits|ct_gone'))
view='www/luci-static/resources/view/'
edit(view+'q10/about.js',('P20-Lab69','P20-Lab70'),
     ('Lab69 改进上行异常后的清理与恢复。','Lab70 优先加速持续上传，按秒清理已失效的连接。PPE 诊断分别显示接口和硬件上行速率。'))
edit(view+'q10/flow.js',('lab===69','lab===70'),('Lab69 驱动','Lab70 驱动'),
     ('自动选择最多 4 条转发的 IPv4 TCP 443 连接。','自动加速最多 4 条持续上传的 IPv4 TCP 443 连接。2 秒内至少 4 个有效数据段，累计达到 4 KiB 后入选。'),
     ("   ['连接停滞事件'", """   ['上行候选','qdma_candidates'],['达到上传门槛','qdma_qualified'],
   ['满槽等待','qdma_full_waits'],['上行失效连接','qdma_ct_gone'],
   ['连接停滞事件'"""),
     ('上行每次恢复后重新计数','上行选流计数在每次恢复后重置'))
edit(view+'q10/ppe.js',('b.lab===69','b.lab===70'),
     ("format:'q10-ppe-69'", "format:'q10-ppe-70'"),
     ('蜂窝下行已包含 PPE 的 IP 字节。','上行合计包含蜂窝接口发送量和同通道硬件上行。切换接口或重载模块后首个间隔显示为 —。蜂窝下行已包含 PPE 的 IP 字节。'),
     ('function label(x)', (src/'rates.js').read_text()+'\nfunction label(x)'),
     ("tx=delta(prev,b,'cell_tx_bytes')","uplink=uplinkDelta(prev,b),tx=uplink.total"),
     ('rx_delta:rx,tx_delta:tx','rx_delta:rx,tx_delta:tx,cell_tx_delta:uplink.cell,hw_tx_delta:uplink.hardware'),
     ("     ['USB / Wi-Fi 发送 Mbps'", """     ['上行拆分 · 接口 / 硬件 Mbps',speed(uplink.cell)+' / '+speed(uplink.hardware)],
     ['USB / Wi-Fi 发送 Mbps'"""),
     ("      ['上行建表 / 清理 / 软件接续'", """      ['上行候选 / 达标 / 入选',[u.candidates,u.qualified,u.selected].map(label).join(' / ')],
      ['观察期软件转发 / 重复段',[u.probation,u.duplicate].map(label).join(' / ')],
      ['候选超时重建 / 缓存替换',[u.expired,u.evicted].map(label).join(' / ')],
      ['连接校验拒绝 / 表项冲突',[u.ct_reject,u.slot_reject].map(label).join(' / ')],
      ['满槽等待连接 / 绕行报文 / 最长等待 ms',[u.full_waits,u.full_bypass,u.max_wait_ms].map(label).join(' / ')],
      ['跟踪失效 / 空闲回收',[u.ct_gone,u.idle_retired].map(label).join(' / ')],
      ['末包至发现失效最长 ms / 清表最长 μs',[u.max_gone_gap_ms,u.max_retire_us].map(label).join(' / ')],
      ['上行建表 / 清理 / 软件接续'"""),
     ("'TCP 已关闭且跟踪已释放'][code]||'—'", "'TCP 已关闭且跟踪已释放'][code]||(code===18?'下行连接跟踪已释放，已隔离':'—')"))
system=(r/view/'status/include/10_system.js').read_text()
assert "kernel=boardinfo.kernel||" in system and 'kernel+=' not in system
assert 'q10-ppe-69' not in (r/view/'q10/ppe.js').read_text()
