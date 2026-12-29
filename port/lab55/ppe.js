'use strict';
'require view';
'require rpc';
'require poll';
'require q10layout as q';
const get=rpc.declare({object:'q10',method:'ppe_sample',expect:{}});
function delta(a,b,k){
 return a && b.t>a.t && b.t-a.t<16 && a.dev===b.dev &&
 Number.isFinite(a[k]) && b[k]>=a[k] ? b[k]-a[k] : null;
}
function label(x){return x==null?'—':String(x);}
function reason(code){
 return ['无','收尾控制包','连接尚未同步','收尾超时','尾包超过额度','表项已释放','发送失败或内存不足','连接或路径不符','其他校验异常','UDP 零校验和','UDP 长度异常','TCP 已关闭','TCP 已关闭且跟踪已释放'][code]||'—';
}
function locked(b) {
 return b.errno || b.med_rejected || b.nonhost || b.bid_mismatch || b.hard_drop ||
  (b.edma_drops || 0) > (b.soft_drop || 0);
}
function classify(b,quiet){
 if(!b.ppe)return '未检测到 PPE 接口，仅记录接口流量。';
 if(locked(b))return '新增绑定已锁定，请先导出诊断记录。';
 if(b.cooldown>0)return '暂时回退软件，距重试约 '+b.cooldown+' 秒。';
 if(b.up===0)return '蜂窝接口未连接，请检查数据呼叫结果。';
 if(b.stage<2)return '正在等待 MED 就绪。';
 if(quiet>=20)return '连续 '+Math.round(quiet)+' 秒有上行、未见蜂窝下行和 MED 增量。请核对下载是否仍在进行。';
 if(b.paused && b.binding_enabled)return '已暂停新增绑定，已有流可能仍在。';
 if(b.edma_rx>0 && b.bind_transitions>0 && b.lan_queued>0)return '已观察到硬件回包和网桥入队，请核对客户端收包。';
 if(b.binding_enabled)return b.paused?'已暂停新增绑定，已有流可能仍在。':'已启用 PPE，请结合实际下载和回包计数判断。';
 return '普通转发 · 硬件绑定关闭';
}
return view.extend({
 handleSave:null,handleSaveApply:null,handleReset:null,
 render(){
  let records=[],prev=null,quiet=0;
  const link=E('a',{href:L.url('admin/network/q10-flow')},['前往网络 → 流量加速设置 PPE']);
  const title=E('strong',{},['读取中…']), hint=q.note('每 5 秒采样一次'), body=E('div'), recent=E('div',{style:'overflow-x:auto'});
  const save=q.btn('导出记录',()=>{
   const url=URL.createObjectURL(new Blob([JSON.stringify({format:'q10-ppe-55',samples:records},null,1)],{type:'application/json'}));
   const link=document.createElement('a');link.href=url;link.download='Q10-PPE-'+Date.now()+'.json';document.body.appendChild(link);link.click();link.remove();setTimeout(()=>URL.revokeObjectURL(url),5000);
  },true);
  save.disabled=true;
  const line=(k,v)=>E('div',{style:'display:flex;justify-content:space-between;gap:16px;padding:9px 0;border-bottom:1px solid var(--q-line);flex-wrap:wrap'},[E('span',{},[k]),E('strong',{},[v])]);
  function remember(r){records.push(r);if(records.length>360)records.shift();save.disabled=false;}
  let pending=false;
  async function tick(){
   if(pending || (typeof document!=='undefined' && document.hidden))return;
   pending=true;
   try{
    const b=await get();
    if(!Number.isFinite(b.t))throw Error('采样失败');
    const rx=delta(prev,b,'cell_rx_bytes'),tx=delta(prev,b,'cell_tx_bytes'),med=delta(prev,b,'med_consumed');
    quiet=tx>0 && rx===0 && med===0 && b.up===1 ? quiet+b.t-prev.t : 0;
    const fields=(...keys)=>keys.map(k=>label(b[k])).join(' / ');
    const rat=({7:'LTE',10:'LTE',11:'NR SA',12:'NR',13:'NR NSA'})[b.act]||'—';
    const dt=prev?b.t-prev.t:0;
    const speed=n=>n==null?'—':(n*8/dt/1e6).toFixed(2);
    const version=b.lab?'PPE Lab'+b.lab:b.ppe?'PPE':'P20';
    title.textContent=version+'  ·  '+classify(b,quiet);
    const usb=delta(prev,b,'usb_tx_bytes'),wifi=delta(prev,b,'wifi_tx_bytes');
    const hw=delta(prev,b,'ppe_ip_bytes'),hwUsb=delta(prev,b,'usb_ip_bytes');
    const hwWifi=delta(prev,b,'wifi_ip_bytes'),hwExt=delta(prev,b,'ext_ip_bytes');
    const hwV6=delta(prev,b,'v6_ip_bytes'),hwUdp=delta(prev,b,'udp_ip_bytes');
    remember(Object.assign({at:new Date().toISOString(),med_delta:med,ppe_ip_delta:hw,usb_ip_delta:hwUsb,wifi_ip_delta:hwWifi,ext_ip_delta:hwExt,rx_delta:rx,tx_delta:tx},b));prev=b;
    hint.textContent='开机 '+Math.floor(b.t)+' 秒 · 已记录 '+records.length+' 次 · 最近 '+new Date().toLocaleTimeString();
    const rows=[
     ['蜂窝接口',label(b.dev)+' · '+(b.up===1?'已连接':b.up===0?'未连接':'未知')],
     ['基带状态 / 最近拨号结果',fields('md','result')],
     ['无线制式 / SINR / 缓存秒数',rat+' / '+label(b.sinr)+' dB / '+label(b.radio_age)],
     ['下行 / 上行  Mbps',speed(rx)+' / '+speed(tx)],
     ['USB / Wi-Fi 发送 Mbps',speed(usb)+' / '+speed(wifi)],
     ['USB 发送错误 / 丢弃',fields('usb_tx_errors','usb_tx_dropped')]];
    if(b.lab===55 && b.ppe) rows.push(
     ['数据通道 / PPE1 建表阈值',[2,3].includes(b.wan_channel)?'ccmni'+b.wan_channel+' / '+b.bind_rate:'暂停新增绑定'],
     ['硬件下行 IP 字节 · ccmni2 / ccmni3',fields('ccmni2_bytes','ccmni3_bytes')],
     ['通道不匹配，跳过绑定',fields('channel_miss')],
     ['QUIC 初始包 / 提前判定 / 随后绑定',fields('quic_initial','quic_advance','quic_advanced_bind')],
     ['UDP 443 未达 ASSURED 的探测次数',fields('udp443_unassured')],
     ['TCP 首次 SYN / 重发 / 配对 / 采样冲突',b.syn_monitor?fields('syn_first','syn_retry','syn_paired','syn_conflict'):'观测未启用'],
     ['SYN 等待至少 1 秒 / 其中有重发',fields('syn_slow','syn_slow_retry')],
     ['上行候选字节 · TCP / UDP（软件路径）',fields('up_tcp_bytes','up_udp_bytes')],
     ['上行大包数 / 下行已绑定时的上行字节',fields('up_large','up_live_bytes')],
     ['关闭隔离 · 首帧前 / 超过 20 秒',fields('close_early','close_late')],
     ['硬错误 · 归属 / 关闭 / 其他',fields('hard_identity','hard_close','hard_other')],
     ['IPv6 跟踪丢失 / 表项失效 / 超出尾包上限 / 关闭竞态',fields('recent6','retired6','budget6','race6')],
     ['IPv6 关闭隔离 / 排空丢弃',fields('closed6','drain6')],
     ['USB 断开通知 / 回收表项 / 跳过 / 迟到包',fields('usb_disconnect','usb_retired','usb_skip','usb_late')],
     ['Wi-Fi 队列忙，暂缓绑定次数',fields('wifi_busy')],
     ['5 GHz 发送错误 / 接收静默秒数 / 恢复尝试',fields('ap_errors','ap_quiet','ap_attempts')],
     ['FW4 回收 / 跳过 / 迟到包 / 未跟踪',fields('fw4_retired','fw4_skip','fw4_late','track_miss')],
     ['USB 策略拒绝 · 软件已接管 / 标记或辅助模块 / NAT / 其他',fields('usb_sw','usb_mark','usb_nat','usb_misc')],
     ['IPv6 首包关闭后排空 / RX0、RX1 预算用尽',fields('short6','full0','full1')],
     ['上行核对开关 / 候选 / 匹配 IPv4、IPv6',fields('up_probe','up_plan','up_match4','up_match6')],
     ['上行未匹配 / 队列余量不足（仅观测）',fields('up_miss','up_pressure')],
     ['上行匹配队列 0 / 1 / 2 / 3',fields('up_q0','up_q1','up_q2','up_q3')],
     ['其他出口策略拒绝 / USB 离线跳过探测 / 双向宽限',fields('other_policy','usb_offline','usb_bidir')],
     ['USB 离线拦截 / 延长等待 / 回退',fields('usb_flood','usb_grace','usb_fallback')],
     ['接收积压丢包累计 · CPU 0 / 1 / 2 / 3',fields('rxdrop0','rxdrop1','rxdrop2','rxdrop3')],
     ['无线客户端离线 / 回收 / 跳过 / 迟到包 / 阻止重绑',fields('wifi_left','wifi_retired','wifi_skip','wifi_late','wifi_blocked')],
     ['主 AP 普通流量队列',b.fq_active===1?'fq_codel · 512 包 · 5 ms':b.fq_active===0?'保留原队列':'等待采样'],
     ['fq_codel 发包 / 丢弃 / 超限丢弃 / ECN 标记',b.fq_active===1?fields('fq_sent','fq_drop','fq_overlimit','fq_ecn'):'—'],
     ['无线接口接收丢包累计',fields('aprxdrop')],
     ['无线 WMM 待发 · 0 / 1 / 2 / 3',b.ap_wmm_peak>=0?fields('ap_q0','ap_q1','ap_q2','ap_q3'):'等待采样'],
     ['CPU 使用率 / 温度', (b.cpu_pct>=0?b.cpu_pct+'%':'—')+' / '+(b.cpu_mc!=null&&b.cpu_mc!==-1?(b.cpu_mc/1000).toFixed(1)+' °C':'—')],
     ['无线适配器待发 / 最大 WMM 队列 / 发送超时',b.ap_pending>=0?fields('ap_pending','ap_wmm_peak','ap_timeout'):'高负载时采样'],
     ['临时诊断落盘',b.flash_active===1?'已开启，剩余约 '+Math.ceil(b.flash_remaining/60)+' 分钟':b.flash_active===0?'已关闭':'等待时钟'],
     ['PPE 下行 Mbps',speed(hw)],
     ['PPE 速率 · USB / Wi-Fi / 外接网卡 Mbps',[hwUsb,hwWifi,hwExt].map(speed).join(' / ')],
     ['PPE 速率 · IPv6 / UDP Mbps',speed(hwV6)+' / '+speed(hwUdp)],
     ['PPE 累计 IP 字节 / 二层字节',fields('ppe_ip_bytes','ppe_l2_bytes')],
     ['已计入连接跟踪的 IP 字节',fields('ct_ip_bytes')],
     ['尾包入队 · 纯 ACK / 数据 / 其中超过 100 ms',fields('tail_ack_ok','tail_data_ok','tail_extended')],
     ['尾包超时 · 纯 ACK / 数据',fields('tail_ack_expired','tail_data_expired')],
     ['疑似重传 · 重复数据段 / 重复 ACK 观测',fields('repeat_seq','repeat_ack')],
     ['初检拒绝 · 总计 / 状态 / 策略 / 地址或端口',fields('probe_reject','probe_state','probe_policy','probe_tuple')],
     ['复检拒绝 · 表项变化 / 连接变化 / 无有效预约',fields('bind_changed','bind_recheck','bind_no_wait')]);
    if(b.ppe) rows.push(
     ['阶段 / 错误码 / 双表',fields('stage','errno','tables')],
     ['MED 累计 / 本次增量',fields('med_consumed')+' / '+label(med)],
     ['拒绝 / 非 HOST / BID 错配',fields('med_rejected','nonhost','bid_mismatch')],
     ['MDMA 提交 / 完成 · FDMA 完成',fields('mdma_ctx','mdma_done')+' · '+fields('fdma_done')],
     ['HOST 写 / 读 · PIT NAT 写 / 读',fields('wr','rd')+' · '+fields('pit_wr','pit_rd')],
     ['已调整 TCP 窗口检查的连接数',fields('ct_synced')],
     ['绑定 / EDMA 接收 / 丢弃',fields('bind_transitions','edma_rx','edma_drops')],
     ['发现 FIN 表项 / 延迟包入队 / 表项失效丢弃',fields('fin_seen','tail_queued','stale_drop')],
     ['已有连接停滞事件',label(b.flow_stalls)],
     ['临时拒收 / 锁定错误 / 等待秒数',fields('soft_drop','hard_drop','cooldown')],
     ['USB 标记 / 绑定 / 入队',fields('usb_tagged','usb_bound','usb_queued')],
     ['Wi-Fi 标记 / 绑定 / 入队',fields('wifi_tagged','wifi_bound','wifi_queued')],
     ['基带达标 / 已标记 / 网桥见到标记',fields('rx_rate','rx_tag','bridge_seen')],
     ['聚合或超长 / 标记失败',fields('large','tag_failed')],
     ['策略 / TCP 老化秒数 / UDP 老化秒数',fields('profile','tcp_age','udp_age')],
     ['UDP 延长观察 / 疑似回包间断',fields('udp_grace','udp_gaps')],
     ['TCP 重试 / 重新绑定 / 重试后转软件',fields('tcp_retry','tcp_rebound','retry_sw')],
     ['外接网卡标记 / 绑定 / 入队',fields('ext_tagged','ext_bound','ext_queued')],
     ['UDP 绑定 / 入队',fields('udp_bound','udp_queued')],
     ['原生 IPv6 绑定 / 入队',fields('v6_bound','v6_queued')],
     ['非 443 TCP 绑定 / 入队',fields('non443_bound','non443_queued')],
     ['等待超时 / 取消 / 表项失效 / 活跃时回退',fields('wait_timeout','wait_cancel','bound_lost','established_return')],
     ['上行观察包 / 大流量优先转软件次数',fields('up_seen','up_sw')],
     ['TCP 检查次数 / 未找到连接 / 连接不符',fields('tcp_checks','ct_lookup','ct_tuple')],
     ['尝试建表 / 驱动拒绝 / 表项状态变化',fields('attempted','bind_reject','state_miss')],
     ['网桥达标 / 符合条件 / 地址未确认',fields('rate_hits','eligible','peer_fail')]);
    if(b.lab===55 && (b.edma_drops || b.tail_queued))rows.push(
     ['最近一次尾包或丢包',b.last_late?'延迟包入队':'拒收'],
     ['硬件表项 / 连接状态 / TCP 标志',(['无效','未绑定','已绑定','FIN'][b.last_foe]||'未知')+' / '+(b.last_tcp===255?'未知':label(b.last_tcp))+' / '+(b.last_tcp===255?'未知':label(b.last_flags))],
     ['原因码 / 来源端口 / 包长',fields('last_crsn','last_sp','last_len')],
     ['队列 / 描述符 / 表项编号',fields('last_ring','last_idx','last_key')]);
    if(b.lab===55)rows.push(['UDP 拒收 · 零校验和 / 长度异常',fields('udp_zero_reject','udp_length_reject')],
     ['TCP 关闭后丢弃 / 跟踪释放后丢弃',fields('tcp_closed_drop','tcp_drain_drop')],
     ['收尾控制包 / 未同步 / 超时 / 超额',fields('tail_control','tail_unsynced','tail_expired','tail_limit')],
     ['发送异常 / 进入冷却次数',fields('tx_pressure','recoveries_started')],
     ['冷却原因 · 发送压力 / 连续异常',fields('cooldown_tx','cooldown_burst')],
     ['首次拒收原因',reason(b.first_code)],['首次路径 / 包长 / 表项 / 剩余额度',fields('first_path','first_len','first_key','first_remaining')],
     ['最近拒收原因',reason(b.drop_code)],['最近路径 / 包长 / 表项 / 剩余额度',fields('drop_path','drop_len','drop_key','drop_remaining')]);
    if(b.lab===55)rows.unshift(['允许新增绑定',b.binding_enabled&&!b.paused?'是':'否'],['等待建表 / 回退软件 / 冲突',fields('sw_wait','sw_return','sw_conflict')]);
    if(b.lab>=6)rows.push(['SSR0 PIT 写 / 读',fields('ssr0_wr','ssr0_rd')],['SSR1 写 / 读',fields('ssr1_wr','ssr1_rd')],['BAT 写 / 读',fields('bat_wr','bat_rd')]);
    body.replaceChildren(...rows.map(a=>line(...a)));
    recent.replaceChildren(...records.slice(-6).reverse().map(r=>line(r.at.slice(11,19)+' UTC',r.gap?'管理连接中断':'MED +'+label(r.med_delta)+'  ·  RX '+label(r.rx_delta)+' B')));
   }catch(e){prev=null;quiet=0;remember({at:new Date().toISOString(),gap:true});title.textContent='未取到数据，等待重连';hint.textContent='下方保留上次成功读数。可先导出已有记录。';}finally{pending=false}
  }
  poll.add(tick,5);
  return q.page('PPE 诊断',[
   q.panel('采样状态',[title,hint,link,q.note('蜂窝下行已包含 PPE 的 IP 字节。IPv6 和 UDP 可重叠。重复序号或 ACK 仅供排查。记录每 5 秒采样，最多保留 360 次。')],save),
   q.panel('实时计数',[body]),
   q.panel('最近采样',[recent,q.note('每 5 秒采样一次。入队不等于客户端收包成功，测试文件请同时核对哈希。')])
  ]);
 }
});
