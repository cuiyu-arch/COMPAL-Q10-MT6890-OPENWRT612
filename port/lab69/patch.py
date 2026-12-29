from pathlib import Path
import sys

r=Path(sys.argv[1])
old='6.12.118-q10-openwrt-nvmex-P20-Lab68'
abi=old[:-2]+'69'

def edit(file,*changes):
    p=r/file
    s=p.read_text()
    for a,b in changes:
        assert a in s,(file,a)
        s=s.replace(a,b)
    p.write_text(s)

for f in ('q10-modem-ram-start','q10-modem-ram-setup','q10-provision','q10-usb-up','q10-modem-devices-bind','q10-wifi-cell-up','q10-modem-pmic-probe','q10-modem-probe','q10-wifi-probe'):
    edit('usr/sbin/'+f,('nvmex-P20-Lab68','nvmex-P20-Lab69'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):
    edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):
    assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):
    edit(f,('system_lab Lab68','system_lab Lab69'))
edit('usr/libexec/q10-ppe-control',('"$lab" != 68','"$lab" != 69'),
     ('if [ -s /tmp/q10-qdma-auto ];then /usr/sbin/q10-qdma-flow watch || :;fi',
      '''if [ -s /tmp/q10-qdma-auto ] || [ -e /tmp/q10-qdma-hold ] ||
     { [ "$last" = active ] && [ "$(uci -q get firewall.q10ppe.uplink)" = 1 ]; };then
   /usr/sbin/q10-qdma-flow watch || :
  fi'''),
     ('q10_lan_egress\\+|Q10 PPE:', 'q10_lan_egress\\+|q10_qdma_flow|Q10 PPE:'))
edit('usr/lib/q10/q10-ppe.lua',('r.lab==68','r.lab==69'))
edit('usr/libexec/q10-flow',("echo '}'",r'''if [ -r /proc/q10_qdma_flow ];then
 awk '{for(i=1;i<=NF;i++)if($i~/^(enabled|resident|submitted|reclaimed|mdma_seen|software|retired_total|published_total|renewals|pinned|dirty)=[0-9]+$/){split($i,a,"=");printf ",\"qdma_%s\":%s",a[1],a[2]}}' /proc/q10_qdma_flow || :
fi
if [ -s /tmp/q10-qdma-hold ];then printf ',"qdma_hold":1';fi
echo '}' '''))
view='www/luci-static/resources/view/'
edit(view+'q10/about.js',('P20-Lab68','P20-Lab69'),('Lab68 对连接跟踪已释放的 IPv4 TCP 表项单独清理。上行支持手动开启 HTTPS 自动选流。','Lab69 改进上行异常后的清理与恢复。网络 → 流量加速可选择常驻自动上行。'))
edit(view+'q10/flow.js',('lab===68','lab===69'),('Lab68 驱动','Lab69 驱动'),
    ('PPE 仅加速下行，','PPE 默认加速下行，可选常驻上行。'),
    ('  for(const [k,title,min,max,desc] of [',"""  const uplink=s.option(form.Flag,'q10_uplink','常驻硬件上行（实验）','自动选择最多 4 条转发的 IPv4 TCP 443 连接。异常时回退软件，服务持续检查状态。关闭时仍可使用限时测试。');
  uplink.depends('q10mode','ppe');uplink.rmempty=false;uplink.retain=true;
  uplink.cfgvalue=()=>uci.get('firewall','q10ppe','uplink')==='1'?'1':'0';
  uplink.write=(id,val)=>uci.set('firewall',section(),'uplink',val==='1'?'1':'0');
  for(const [k,title,min,max,desc] of ["""),
    ("    summary.textContent=describe(v);","""    summary.textContent=describe(v);
    if(v.qdma_enabled)summary.textContent+=' · '+(v.qdma_resident?'常驻上行已开启':'上行测试中')+' · 本轮提交 / 回收 / MDMA '+[v.qdma_submitted,v.qdma_reclaimed,v.qdma_mdma_seen].map(format).join(' / ');
    else if(v.qdma_dirty||v.qdma_pinned)summary.textContent+=' · 上行清理未确认，已回退软件';
    else if(v.qdma_hold)summary.textContent+=' · 上行已暂停，请检查诊断记录';
    else if(uci.get('firewall','q10ppe','uplink')==='1'&&v.mode==='active')summary.textContent+=' · 等待上行启动或恢复';"""),
    ('PPE 计数从开机起累计','下行 PPE 计数从开机起累计，上行每次恢复后重新计数'))
edit(view+'q10/ppe.js',('lab===68','lab===69'),('q10-ppe-68','q10-ppe-69'))
# system.board.kernel is already the complete UTS release. No second suffix.
system=(r/view/'status/include/10_system.js').read_text()
assert "kernel=boardinfo.kernel||" in system and 'kernel+=' not in system

diag=Path(__file__).with_name('sample.lua').read_text()
edit('usr/lib/q10/q10-ppe.lua',('print(json.stringify(r))',diag+'print(json.stringify(r))'))
edit(view+'q10/ppe.js',('    if(b.lab===69 && b.ppe) rows.push(','''    if(b.qdma){
     const u=b.qdma;
     rows.push(['硬件上行',u.enabled?(u.resident?'常驻自动选流':'限时测试'):'软件转发'],
      ['提交 / 回收 / MDMA',[u.submitted,u.reclaimed,u.mdma_seen].map(label).join(' / ')],
      ['上行建表 / 清理 / 软件接续',[u.published_total,u.retired_total,u.software].map(label).join(' / ')]);
    }
    if(b.qdma_last){
     const x=b.qdma_last;
     rows.push(['上次上行异常',label(x.reason)],
      ['补回收 / MDMA 后到 / 同序号重传',[x.late_reclaim,x.late_mdma,x.software_same_seq].map(label).join(' / ')],
      ['异常后等待 / 清理完成（微秒）',[x.drain_us,x.cleanup_us].map(label).join(' / ')]);
    }
    if(b.qdma_hold)rows.push(['上行暂停原因',label(b.qdma_hold)]);
    if(b.lab===69 && b.ppe) rows.push('''))
