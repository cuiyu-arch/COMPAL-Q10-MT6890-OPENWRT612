"""Build Lab72 from the unmodified Lab71 image plus guarded uplink recovery."""
from pathlib import Path
import sys,hashlib
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab71'
abi=old[:-2]+'72'
def edit(name,*pairs):
    p=r/name
    text=p.read_text()
    for a,b in pairs:
        assert a in text,(name,a)
        text=text.replace(a,b)
    p.write_text(text)
for f in ('q10-modem-ram-start','q10-modem-ram-setup','q10-provision','q10-usb-up',
          'q10-modem-devices-bind','q10-wifi-cell-up','q10-modem-pmic-probe',
          'q10-modem-probe','q10-wifi-probe'):
    edit('usr/sbin/'+f,('nvmex-P20-Lab71','nvmex-P20-Lab72'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab71','system_lab Lab72'))
web='www/luci-static/resources/'
view=web+'view/q10/'
mem=r/web/'view/status/include/20_memory.js'
assert hashlib.sha256(mem.read_bytes()).hexdigest()=='6866fd4d1a2b607a34a55cd7efc2a4260d52040aedcd24a7d59deff44844a728'
edit('usr/libexec/q10-ppe-control',('"$lab" != 71','"$lab" != 72'))
edit('usr/lib/q10/q10-ppe.lua',('r.lab==71','r.lab==72'),
     ("if k:match('header$')", "if k:match('_reg$') or k:match('header$')"),
     ('qdma_idle ppe0_busy prior_retries',"""recovery_wait held_slots retry_count retry_ms recovered identity_lost simulated_ms late_us wait_ms
 ppe_busy_samples tx_busy_samples mdma_moves invalid_ring min_gap ring_bypass busy_bypass cache_syncs cache_fail
 rx_count rx_cpu rx_dma tx_cpu tx_dma ppe0_reg cache_reg qdma_reg fault_header
 fault_ppe_reg fault_cache_reg fault_ka_reg fault_qdma_reg fault_desc fault_done unreclaimed fault_rx_cpu fault_rx_dma fault_tx_cpu fault_tx_dma
 qdma_idle ppe0_busy prior_retries"""))
edit(view+'flow.js',('lab===71','lab===72'),('Lab71 驱动','Lab72 驱动'))
edit(view+'about.js',('P20-Lab71','P20-Lab72'),
     ('Lab71 为握手较慢的 TCP 连接增加一次建表机会，修正空闲误暂停和顶栏硬件上传统计。',
      'Lab72 在硬件上行异常时保留待清理表项，确认硬件空闲后重试清理。PPE 诊断新增队列指针和恢复记录。'))
edit(view+'ppe.js',('b.lab===71','b.lab===72'),("format:'q10-ppe-71'","format:'q10-ppe-72'"),
     ("      ['本轮上行候选", """      ['上行清理状态',u.identity_lost?'硬件配置已变更':u.recovery_wait?'等待硬件空闲':u.dirty||u.pinned?'保护暂停':u.recovered?'延迟清理完成':u.enabled?'运行中':'空闲'],
      ['待清理 / 复查次数 / 下次间隔 ms',[u.held_slots,u.retry_count,u.retry_ms].map(label).join(' / ')],
      ['PPE0 忙 / QDMA 忙 / MDMA 移动次数',[u.ppe_busy_samples,u.tx_busy_samples,u.mdma_moves].map(label).join(' / ')],
      ['MDMA 上行 CPU / DMA / 环长度',[u.rx_cpu,u.rx_dma,u.rx_count].map(label).join(' / ')],
      ['提交前绕行（PPE 忙 / 环余量不足）',[u.busy_bypass,u.ring_bypass].map(label).join(' / ')],
      ['PPE0 缓存同步 / 失败',[u.cache_syncs,u.cache_fail].map(label).join(' / ')],
      ['本轮上行候选"""),
     ("      ['补回收 / MDMA", """      ['上次故障 MDMA 提交前 / 故障时 / 结束时',[x.fault_mdma_before,x.fault_rx_dma,x.mdma_end].map(label).join(' / ')],
      ['上次故障复查 / 已建表 / 已清理',[x.retry_count,x.published_total,x.retired_total].map(label).join(' / ')],
      ['补回收 / MDMA"""))
assert 'kernel+=' not in (r/web/'view/status/include/10_system.js').read_text()
assert 'recovery_wait' in (r/'usr/sbin/q10-qdma-flow').read_text()
