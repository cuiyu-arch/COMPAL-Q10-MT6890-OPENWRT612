"""Apply the Lab89 root overlay to the pinned Lab86 release."""
from pathlib import Path
import sys
r=Path(sys.argv[1])
src=Path(__file__).parent
old='6.12.118-q10-openwrt-nvmex-P20-Lab86'
abi=old[:-2]+'89'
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
    edit('usr/sbin/'+f,('nvmex-P20-Lab86','nvmex-P20-Lab89'))
for f in ('lib/q10/kernelrelease','etc/q10-build.json'):edit(f,(old,abi))
(r/'lib/modules'/old).rename(r/'lib/modules'/abi)
for f in (r/'lib/q10').glob('*.ko'):assert (r/'lib/modules'/abi/f.name).samefile(f)
for f in ('usr/libexec/rpcd/q10','usr/sbin/q10-ports'):edit(f,('system_lab Lab86','system_lab Lab89'))
web='www/luci-static/resources/'
view=web+'view/q10/'
import json


def splice(name, begin, end, text):
    p=r/name
    body=p.read_text()
    start=body.index(begin)
    stop=body.index(end,start+len(begin))
    p.write_text(body[:start]+text+body[stop:])

edit('etc/config/firewall', ("config q10_ppe 'q10ppe'\n\toption enabled '1'",
                              "config q10_ppe 'q10ppe'\n\toption enabled '0'\n\toption uplink '0'"))
splice('etc/init.d/q10-services',' procd_open_instance sqm\n',' procd_open_instance cellwatch\n','')
sq='usr/libexec/q10-sqm'
ctrl='usr/libexec/q10-ppe-control'
edit(sq, ('tick(){','sqm_tick(){'),
     ("! grep -q '^paused=1 ' /proc/q10_ppe_status", '! detached'),
     ("trap 'stop off;exit 0' INT TERM\nwhile :;do tick; sleep 4;done\n",''))
edit(sq,('set -u\n','set -u\n[ "${0##*/}" != q10-sqm ] || exit 1 # controller library only\n'))
splice(ctrl,'tick() {',' if [ -e /tmp/q10/md-exception ]','ppe_tick() {\n')
# firewall_ok checks the running rules before either CAKE or PPE can start.
splice(ctrl,' ft=$(nft list flowtable',' case "$ft" in *\\""$wan"','')
splice(ctrl,' if ! nft list chain',' if [ "$stage" = 3 ];then', ''' if [ "$requested" != 1 ];then
  printf p >"$ctrl" || { pause retry;return; }
  if [ "$stage" = 1 ];then report warmup;return;fi
 fi
''')
splice(ctrl,' while :;do\n  tick','\n}\ncase "', ''' while :;do
  transition
  sleep 3
 done''')
edit(ctrl,('"$lab" != 86','"$lab" != 89'),
     (' binding_enabled= paused=', ' requested= engine_ready= binding_enabled= paused='),
     ('|binding_enabled|paused|','|requested|engine_ready|binding_enabled|paused|'),
     ('[ "$binding_enabled" != 1 ]','[ "$engine_ready" != 1 ]'),
     ('[ "$paused" = 0 ];then report active', '[ "$paused" = 0 ] && [ "$binding_enabled" = 1 ];then report active'),
     ('run() {\n trap \'pause stopped; exit 0\' INT TERM',
      'run() {\n'+(src/'modes.sh').read_text()+'\n trap shutdown_modes INT TERM'))
# Only transitions call the verified detach path. Watchdog pauses keep old owners.
splice(ctrl,' if [ -w "$ctrl" ] &&',' watch=\n report "$1"', ''' if [ -w "$ctrl" ] && [ "$last" != "$1" ];then
  if ! printf 0 >"$ctrl";then report retry;return;fi
 fi
''')
edit('usr/sbin/q10-qdma-flow',
     ('[ -r "$proc" ] || insmod', '''case "${1:-status}" in
    status|stop) [ -r "$proc" ] || exit 0;;
    *) [ "$(cat /tmp/q10-ppe-mode 2>/dev/null)" = active ] &&
       [ "$(uci -q get firewall.q10ppe.enabled)" = 1 ] &&
       [ "$(uci -q get 'firewall.@defaults[0].flow_offloading')" = 1 ] &&
       [ "$(uci -q get 'firewall.@defaults[0].flow_offloading_hw')" = 0 ] &&
       [ "$(uci -q get firewall.q10ppe.sqm)" = 0 ] || exit 1;;
esac
[ -r "$proc" ] || insmod'''))
edit('usr/sbin/q10-qdma-trial',
     ('[ -r "$node" ] || insmod', '''if [ "${1:-status}" = status ];then
    [ -r "$node" ] || exit 0
else
    [ "$(cat /tmp/q10-ppe-mode 2>/dev/null)" = active ] &&
    [ "$(uci -q get firewall.q10ppe.enabled)" = 1 ] &&
    [ "$(uci -q get firewall.q10ppe.sqm)" = 0 ] || exit 1
fi
[ -r "$node" ] || insmod'''))
edit('usr/libexec/q10-wifi-watch',
 ('if [ -r /proc/q10_ppe_brief ] &&', '''if [ -r /tmp/q10-ppe-mode ] && read -r ppe </tmp/q10-ppe-mode && [ "$ppe" = active ] &&
    [ -r /proc/q10_ppe_brief ] &&'''),
 (' if [ "$now" -lt "$hot" ]; then\n  driver', ''' # Avoid synchronous mwlan debug ioctls on a healthy, busy AP.
 if [ "$now" -lt "$hot" ] && { [ "$quiet" -ge 6 ] || [ "$now" -lt "$fault" ] ||
    [ -e /tmp/q10-wifi-debug ]; }; then
  driver'''))
# Keep the heavy connection walk off the collapsed view.
edit('usr/libexec/rpcd/q10', ('"flow_summary":{}','"flow_summary":{},"flow_details":{}'),
 (' flow_summary) exec timeout -k 1 4 /usr/libexec/q10-flow;;',
  ' flow_summary) exec timeout -k 1 4 /usr/libexec/q10-flow brief;;\n flow_details) exec timeout -k 1 4 /usr/libexec/q10-flow;;'))
acl=r/'usr/share/rpcd/acl.d/luci-app-q10.json'
obj=json.loads(acl.read_text())
obj['luci-app-q10']['read']['ubus']['q10'].append('flow_details')
acl.write_text(json.dumps(obj,ensure_ascii=False,indent=2)+'\n')
edit('usr/libexec/q10-flow',
 ('if [ -r /proc/net/nf_conntrack ]; then','if [ "${1:-full}" = full ] && [ -r /proc/net/nf_conntrack ]; then'),
 ('if [ -r /proc/q10_ppe_status ];then',r'''target=unknown result=stale
if [ -s /tmp/q10-forward-mode ] && read -r wanted actual tick </tmp/q10-forward-mode && read -r now rest </proc/uptime;then
 case "$wanted$actual:$tick" in *[!a-z_0-9:]*|*:|*:[!0-9]*) :;;
  *) if [ "$((${now%%.*}-tick))" -le 12 ];then target=$wanted;result=$actual;fi;;
 esac
fi
printf ',"target":"%s","result":"%s"' "$target" "$result"
if [ "$mode" != disabled ] && [ -r /proc/q10_ppe_status ];then'''))
edit(view+'flow.js',('lab===86','lab===89'),
 ("if(val==='hybrid')uci.set", "if(val!=='ppe')uci.set"),
 ("o.description='智能模式自动调节带宽，减少下载对游戏和远程桌面的影响。';",
  "o.description='保存并应用后自动切换，无需重启。仅两项硬件模式启用 PPE。已有连接可能沿用原路径，请新建连接测速。';"),
 ("const read=rpc.declare({object:'q10',method:'flow_summary',expect:{}});", """const read=rpc.declare({object:'q10',method:'flow_summary',expect:{}});
  const full=rpc.declare({object:'q10',method:'flow_details',expect:{}});
  const details=E('details',{style:'margin:12px 0'},[
   E('summary',{style:'cursor:pointer'},['详细统计']),limits,stats,detail,
   E('p',{},['仅展开时每 5 秒扫描连接。PPE 计数从开机起累计，不能据此判断当前是否启用。'])]);"""),
 ("const v=await read();","const v=await (details.open?full():read());"),
 ('summary.textContent=describe(v);',"""const name=({sw:'软件流量卸载',off:'关闭',sqm:'软件低延迟',ppe:'极速硬件卸载',hybrid:'智能硬件卸载'})[v.target];
    const reason=({switching:'正在切换',cleanup_failed:'旧队列清理未确认',draining:'等待上行队列回收',wifi:'等待无线队列切换',handoff_retry:'等待旧硬件流退出',firewall:'等待防火墙规则生效',conflict:'模式配置冲突，硬件保持关闭',stale:'控制器状态已过期',occupied:'已有其他队列，未覆盖',waiting:'等待蜂窝接口',failed:'队列安装失败',invalid:'带宽设置无效'})[v.result]||messages[v.result]||'等待状态确认';
    const queuesOK=v.target==='hybrid'?v.sqm==='hybrid':v.target==='sqm'?v.sqm==='active':v.sqm==='off';
    const verified=queuesOK && v.result==='applied' && (v.target==='ppe'||v.target==='hybrid'?v.mode==='active'&&v.binding_enabled&&!v.paused: v.mode==='disabled') && !v.flags && !!v.active===!['off','sqm'].includes(v.target);
    summary.textContent=(name?'目标 '+name+' · ':'')+(verified?'已生效 · '+describe(v):reason);"""),
 ("await update();poll.add(update,5);","details.ontoggle=update;await update();poll.add(update,5);"))
splice(view+'flow.js',"   E('details',{style:","   E('a',{href:L.url('admin/system/q10-ppe')}",'   details,\n')
edit(view+'ppe.js',('lab===86','lab===89'),('q10-ppe-86','q10-ppe-89'))
edit(web+'q10-feedback.js',('Lab86','Lab89'))
edit(view+'about.js',('P20-Lab86','P20-Lab89'),
 ('补齐原厂 SIM1 插拔中断配置。遇到读卡异常，请在重启前到“基带与USB”导出 SIM 诊断。',
  '默认采用软件流量卸载。可在流量加速页面查看切换进度及当前生效状态。'))
edit('usr/lib/q10/q10-ppe.lua',
     ("[[lab ct4_retired", "[[lab base_ready attached requested engine_ready residual isolated_stall isolated_rx isolated_late isolate_skip cache_fault ct4_retired"),
     ("r.sample_rev=1", """r.sample_rev=3
r.mode_history=read('/tmp/q10/sqm/transitions')
r.forward=read('/tmp/q10-forward-mode'):match('^([%w_]+ [%w_]+ %d+)')"""))
edit(view+'ppe.js',
     ("if(b.lab===89)rows.unshift(['允许新增绑定'",
      """if(b.lab===89)rows.unshift(['蜂窝接收基础初始化',b.base_ready?'已完成':'等待中'],
       ['硬件接入 / 最近退出检查残留',fields('attached','residual')],['停滞隔离 / 校验隔离 / 迟到丢弃 / 未确认',fields('isolated_stall','isolated_rx','isolated_late','isolate_skip')],['允许新增绑定'"""))
print('PASS Lab89 forwarding overlay')

# Per-connection stalls are handled by the kernel. Keep aggregate no-RX,
# batch timeout and hardware fault guards. Never mask a real MED failure.
splice(ctrl, ' # A per-connection signal', ' if [ "$edma_rx" != "$prev_rx" ];then suspect=0', """ # Local flow stalls never pause another binding.
 trigger=
""")
edit(view+'ppe.js',("'下行连接跟踪已释放，已隔离']", "'下行连接跟踪已释放，已隔离','单连接隔离丢弃']"))

edit(ctrl, (' hard_drop= cooldown=', ' cache_fault= hard_drop= cooldown='),
     ('|hard_drop|cooldown|','|cache_fault|hard_drop|cooldown|'),
     ('if [ "$hard_drop" != 0 ]', 'if [ "$cache_fault" != 0 ] || [ "$hard_drop" != 0 ]'))
for page in ('ppe.js','flow.js'):
    edit(view+page, ("'下行试探提速'];", "'下行试探提速','双向负载保护'];"))
edit(view+'ppe.js',
     ('return b.errno ||', 'return b.cache_fault || b.errno ||'),
     ("['停滞隔离 / 校验隔离", "['硬件缓存同步异常',fields('cache_fault')],['停滞隔离 / 校验隔离"))
edit(view+'about.js', ('默认采用软件流量卸载。','L89 内部验证版，尚未通过真机验收。默认采用软件流量卸载。'))
# A lone silent BIND does not prove the ring stopped. Only arm the
# aggregate watchdog on multiple publications within the same quiet spell.
splice(ctrl,' if [ "$edma_rx" != "$prev_rx" ];then watch=; strikes=0',
       ' if [ -n "$watch" ];then\n  watch=$((watch+1))', ''' if [ "$edma_rx" != "$prev_rx" ];then
  watch=;strikes=0;prev_bind=$bind_transitions
 elif [ -z "$watch" ] && [ "$bind_transitions" -ge "$((prev_bind+2))" ];then
  watch=0;prev_bind=$bind_transitions
 fi
 prev_rx=$edma_rx
''')
edit(ctrl, ('prev_stalls=; ', ''), ('prev_stalls=\n',''), ('watch_tag=\nwatch_bind=\nwatch_wait=\n',''))
