"""Build the on-device fixes separately from the signed Lab70 package."""
import hashlib,sys
from pathlib import Path
base=Path(sys.argv[1])
out=Path(sys.argv[2])
out.mkdir(exist_ok=True)
def transform(name,changes):
    s=(base/name).read_text(encoding='utf8')
    for old,new in changes:
        assert s.count(old)==1,(name,old)
        s=s.replace(old,new)
    (out/name).write_bytes(s.encode())
    return s
control=transform('q10-ppe-control',[
('watch=\nprev_rx=', 'watch=\nwatch_tag=\nwatch_bind=\nwatch_wait=\nprev_rx='),
('flow_stalls= wait_timeout= lab=', 'lan_tagged= flow_stalls= wait_timeout= lab='),
('flow_stalls|wait_timeout|lab|','lan_tagged|flow_stalls|wait_timeout|lab|'),
(''' elif [ "$bind_transitions" != "$prev_bind" ] && [ -z "$watch" ];then watch=0
 fi
 prev_rx=$edma_rx;prev_bind=$bind_transitions''',''' elif [ "$bind_transitions" != "$prev_bind" ] && [ -z "$watch" ];then
  watch=0
  watch_tag=
  # A single last binding may never receive another packet. Only defer
  # the aggregate no_rx countdown on a previously working, idle path.
  # Hard faults, stalls, demand timeouts and cooldown were checked above.
  if [ "$strikes" = 0 ] && [ "$edma_rx" -gt 0 ] &&
     [ "$bind_transitions" = "$((prev_bind+1))" ] && [ -n "$lan_tagged" ];then
   watch_tag=$lan_tagged;watch_bind=$bind_transitions;watch_wait=$wait_timeout
  fi
 fi
 if [ -n "$watch" ] && [ -n "$watch_tag" ];then
  if [ "$watch_tag" = "$lan_tagged" ] && [ "$watch_bind" = "$bind_transitions" ] &&
     [ "$watch_wait" = "$wait_timeout" ];then
   # Never consume the demand watchdog during idle. Keep it armed.
   watch=0
  else
   watch_tag=
  fi
 fi
 prev_rx=$edma_rx;prev_bind=$bind_transitions''')])
lua=transform('q10-ppe.lua',[
("if r.stage then r.ppe=1 end","""if r.stage then r.ppe=1 end
r.ppe_mode=read('/tmp/q10-ppe-mode'):match('^([%w_]+)')
r.sample_rev=1""")])
js=transform('ppe.js',[
("][code]||(code===18?'下行连接跟踪已释放，已隔离':'—');",
 ",'USB 断开后迟到','切换软件转发时迟到','IPv6 近期连接已关闭','IPv6 表项已回收','Wi-Fi 断开后迟到','下行连接跟踪已释放，已隔离'][code]||'—';"),
('function classify(b,quiet){',"""function classify(b,quiet,recent){"""),
(" if(quiet>=20)", """ if(b.ppe_mode==='disabled')return '硬件加速已关闭，当前走软件转发。';
 if(b.ppe_mode==='no_rx'||b.ppe_mode==='stalled')return '建表后未见硬件回包，等待控制器重试。';
 if(b.ppe_mode==='flow_stall'||b.ppe_mode==='wait_stall')return '连接停滞或等待建表超时，暂缓新增绑定。';
 if(quiet>=20)"""),
(" if(b.edma_rx>0 && b.bind_transitions>0 && b.lan_queued>0)return '已观察到硬件回包和网桥入队，请核对客户端收包。';",
 """ if(recent.hw>0)return '本次采样有硬件下行流量。';
 if(recent.hw===0 && recent.rx>0)return '本次蜂窝下行未命中硬件，接口流量也包含本机通信。';
 if(recent.hw===0 && recent.rx===0)return '本次采样没有下行流量。';"""),
("    title.textContent=version+'  ·  '+classify(b,quiet);","""    const current={hw:delta(prev,b,'ppe_ip_bytes'),rx};
    title.textContent=version+'  ·  '+classify(b,quiet,current);"""),
("    remember(Object.assign({at:new Date().toISOString(),med_delta:med,",
 """    const inc=k=>delta(prev,b,k);
    const drops={soft:inc('soft_drop'),closed:inc('tcp_closed_drop'),drain:inc('tcp_drain_drop'),
     unsynced:inc('tail_unsynced'),expired:inc('tail_expired'),hard:inc('hard_drop'),pressure:inc('tx_pressure')};
    const waits=inc('wait_timeout'),bypass=inc('usb_sw'),stall=inc('flow_stalls');
    const group=(...values)=>values.map(label).join(' / ');
    remember(Object.assign({drop_delta:drops,wait_delta:waits,usb_sw_delta:bypass,stall_delta:stall,at:new Date().toISOString(),med_delta:med,"""),
("     ['USB / Wi-Fi 发送 Mbps'", """     ['本次硬件下行 / 上行 Mbps',speed(hw)+' / '+speed(uplink.hardware)],
     ['本次软丢包 / 硬丢包 / 发送压力',group(drops.soft,drops.hard,drops.pressure)],
     ['本次 TCP 关闭 / 排空 / 未同步 / 超时',group(drops.closed,drops.drain,drops.unsynced,drops.expired)],
     ['本次等待建表超时 / USB 软件包 / 停滞',group(waits,bypass,stall)],
     ['USB / Wi-Fi 发送 Mbps'"""),
("['上行候选 / 达标 / 入选'", "['本轮上行候选 / 达标 / 入选'"),
("['TCP 关闭后丢弃 / 跟踪释放后丢弃'", "['累计 TCP 关闭后丢弃 / 跟踪释放后丢弃'"),
("['最近拒收原因',reason(b.drop_code)]","""['最近拒收原因',reason(b.drop_code)],['最近拒收路径 / TCP 状态 / 包长',fields('drop_path','drop_tcp','drop_len')]"""),
("['最近路径 / 包长 / 表项 / 剩余额度',fields('drop_path','drop_len','drop_key','drop_remaining')]", "['最近拒收表项 / 剩余额度',fields('drop_key','drop_remaining')]"),
("上行合计包含蜂窝接口发送量和同通道硬件上行。", "“本次”为相邻采样差值。关闭连接后的迟到包可能被主动丢弃。上行合计包含蜂窝接口发送量和同通道硬件上行。")])
traffic=transform('q10-traffic',[
('''printf '{"dev":"%s","t":%s,"rx":%s,"tx":%s}\\n' "$iface" "$first" "$rx" "$tx"''',r'''# Preserve raw interface counters. A module reload starts a new MDMA meter.
extra=
if [ -r /proc/q10_qdma_flow ]; then
 extra=',"meter_invalid":true'
 epoch= bytes=
 while read -r field second third rest; do
  case "$field" in
   meter_epoch=*)
    epoch=${field#meter_epoch=}
    case "$iface:$second:$third" in
     ccmni2:mdma2_bytes=*:*) bytes=${second#mdma2_bytes=};;
     ccmni3:*:mdma3_bytes=*) bytes=${third#mdma3_bytes=};;
    esac
    break;;
  esac
 done 2>/dev/null </proc/q10_qdma_flow
 case "$epoch:$bytes" in
  :*|*:|*[!0-9:]*) ;;
  *) extra=',"meter_epoch":'"$epoch"',"mdma_bytes":'"$bytes";;
 esac
fi
printf '{"dev":"%s","t":%s,"rx":%s,"tx":%s%s}\n' "$iface" "$first" "$rx" "$tx" "$extra"''')])
header=transform('q10-phone-header.js',[
(" function traffic(){",""" function uploadBytes(a,b){
  if(a.meter_invalid||b.meter_invalid||a.meter_epoch!==b.meter_epoch)return null;
  if(!Number.isSafeInteger(a.tx)||!Number.isSafeInteger(b.tx)||b.tx<a.tx)return null;
  if(a.meter_epoch==null&&a.mdma_bytes==null&&b.mdma_bytes==null)return b.tx-a.tx;
  if(!Number.isSafeInteger(a.meter_epoch)||!Number.isSafeInteger(a.mdma_bytes)||
     !Number.isSafeInteger(b.mdma_bytes)||b.mdma_bytes<a.mdma_bytes)return null;
  return b.tx-a.tx+(b.mdma_bytes-a.mdma_bytes);
 }
 function traffic(){"""),
("&&s.rx>=prev.rx&&s.tx>=prev.tx;", "&&s.rx>=prev.rx;"),
("   tx.textContent='↑ '+(ok?unit((s.tx-prev.tx)/dt):'—');",
 """   const bytes=ok?uploadBytes(prev,s):null;
   tx.textContent='↑ '+(bytes==null?'—':unit(bytes/dt));""")])
token='-q10-lab70-'+hashlib.sha256((js+header+traffic).encode()).hexdigest()[:12]
for name in ['header.ut','head.ut']:
    transform(name,[('-q10-lab70-6641aa5efc73',token)])
print(token)
