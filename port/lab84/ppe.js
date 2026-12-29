'use strict';
'require view';
'require rpc';
'require poll';
'require q10layout as q';
const get=rpc.declare({object:'q10',method:'ppe_sample',expect:{}});
const history=rpc.declare({object:'q10',method:'ar_history',expect:{}});
const actions=['学习','空闲','保持','降速','提速','探测不足','探测缺失，参考历史','调速失败','快速恢复','拥堵降速','持续高延迟保护','稳定速率保护','按实测收敛','二分探测','更新上限','下行积压保护','轻载回升','切换方向','无线排队观察','无线拥堵回调','上行试探提速','观察延迟','下行试探提速'];
const columns='uptime_ms cap_down cap_up ambr_mask down_kbit up_kbit rx_kbit tx_kbit down_action up_action rtt_ms base_ms extra_ms peers v6 stable_down stable_up high_down high_up score_down score_up backlog_down backlog_up mean_bytes_down mean_bytes_up cell_rx_kbit drops_down drops_up queue_guard_down queue_guard_up up_in_kbit up_large_payload_kbit up_ack_kbit up_ack_pkts up_memory_drops up_memory_limit wifi_tx_kbit wifi_overlimit wifi_qlen wifi_congested_epochs mixed_ttl up_backlog_ms up_byte_limit_drops up_byte_limit down_backlog_ms settle_epochs down_memory_drops down_byte_limit_drops down_byte_limit down_memory_limit down_memory_used down_memory_peak wifi_backlog_ms wifi_drops'.split(' ');
const startUplink=rpc.declare({object:'q10-uplink-probe',method:'start',expect:{}});
const readUplink=rpc.declare({object:'q10-uplink-probe',method:'result',expect:{}});
function delta(a,b,k){
 return a && b.t>a.t && b.t-a.t<16 && a.dev===b.dev &&
 Number.isFinite(a[k]) && b[k]>=a[k] ? b[k]-a[k] : null;
}
// MDMA traffic bypasses ccmni TX. Compare module-lifetime counters on the
// current interface only, never per-session counters that reset on recovery.
function uplinkDelta(a,b){
 const cell=delta(a,b,'cell_tx_bytes');
 const missing={cell,hardware:null,total:null};
 if(cell==null || !Number.isFinite(cell))return missing;
 if(!a.qdma && !b.qdma)return {cell,hardware:0,total:cell};
 if(!a.qdma || !b.qdma || !Number.isFinite(b.qdma.meter_epoch) ||
    a.qdma.meter_epoch!==b.qdma.meter_epoch)return missing;
 const key=b.dev==='ccmni2'?'mdma2_bytes':b.dev==='ccmni3'?'mdma3_bytes':null;
 if(!key)return missing;
 const start=a.qdma[key],end=b.qdma[key];
 if(!Number.isFinite(start)||!Number.isFinite(end)||end<start)return missing;
 const hardware=end-start;
 return {cell,hardware,total:cell+hardware};
}

function label(x){return x==null?'—':String(x);}
function reason(code){
 return ['无','收尾控制包','连接尚未同步','收尾超时','尾包超过额度','表项已释放','发送失败或内存不足','连接或路径不符','其他校验异常','UDP 零校验和','UDP 长度异常','TCP 已关闭','TCP 已关闭且跟踪已释放','USB 断开后迟到','切换软件转发时迟到','IPv6 近期连接已关闭','IPv6 表项已回收','Wi-Fi 断开后迟到','下行连接跟踪已释放，已隔离'][code]||'—';
}
function locked(b) {
 return b.errno || b.med_rejected || b.nonhost || b.bid_mismatch || b.hard_drop ||
  (b.edma_drops || 0) > (b.soft_drop || 0);
}
function classify(b,quiet,recent){
 if(!b.ppe)return '未检测到 PPE 接口，仅记录接口流量。';
 if(locked(b))return '新增绑定已锁定，请先导出诊断记录。';
 if(b.cooldown>0)return '暂时回退软件，距重试约 '+b.cooldown+' 秒。';
 if(b.up===0)return '蜂窝接口未连接，请检查数据呼叫结果。';
 if(b.stage<2)return '正在等待 MED 就绪。';
 if(b.ppe_mode==='disabled')return '硬件加速已关闭，当前走软件转发。';
 if(b.ppe_mode==='no_rx'||b.ppe_mode==='stalled')return '建表后未见硬件回包，等待控制器重试。';
 if(b.ppe_mode==='flow_stall'||b.ppe_mode==='wait_stall')return '连接停滞或等待建表超时，暂缓新增绑定。';
 if(quiet>=20)return '连续 '+Math.round(quiet)+' 秒有上行、未见蜂窝下行和 MED 增量。请核对下载是否仍在进行。';
 if(b.paused && b.binding_enabled)return '已暂停新增绑定，已有流可能仍在。';
 if(recent.hw>0)return '本次采样有硬件下行流量。';
 if(recent.hw===0 && recent.rx>0)return '本次蜂窝下行未命中硬件，接口流量也包含本机通信。';
 if(recent.hw===0 && recent.rx===0)return '本次采样没有下行流量。';
 if(b.binding_enabled)return b.paused?'已暂停新增绑定，已有流可能仍在。':'已启用 PPE，请结合实际下载和回包计数判断。';
 return '普通转发 · 硬件绑定关闭';
}
return view.extend({
 handleSave:null,handleSaveApply:null,handleReset:null,
 render(){

  let records=[],prev=null,quiet=0;
  let uplinkReport='', watchingUplink=false;
  const probeStatus=q.note('空闲 · 上行探测需在 PPE 运行时开始。');
  const probeResult=E('pre',{style:'white-space:pre-wrap;overflow-wrap:anywhere'});
  async function refreshUplink(){
   try{
    const result=await readUplink();
    uplinkReport=result.report||'';
    probeResult.textContent=uplinkReport;
    if(uplinkReport.startsWith('state finished')){
     watchingUplink=false;
     startProbe.disabled=false;
     probeStatus.textContent=uplinkReport.includes('\ncompleted 1\n')?'探测完成，可导出记录。':'探测提前结束，可导出已有记录。';
    }
   }catch(e){
    probeStatus.textContent='暂时未读到结果，可稍后重试。';
   }
  }
  const startProbe=q.btn('开始 60 秒上行探测',async()=>{
   startProbe.disabled=true;
   try{
    const result=await startUplink();
    probeStatus.textContent=result.message||'探测启动失败。';
    if(!result.ok){startProbe.disabled=false;return;}
    watchingUplink=true;
    await refreshUplink();
   }catch(e){
    startProbe.disabled=false;
    probeStatus.textContent='未能提交探测请求。';
   }
  },true);
  const loadProbe=q.btn('读取上次结果',refreshUplink,false);
  const link=E('a',{href:L.url('admin/network/q10-flow')},['前往网络 → 流量加速设置 PPE']);
  const title=E('strong',{},['读取中…']), hint=q.note('每 5 秒采样一次'), body=E('div'), recent=E('div',{style:'overflow-x:auto'});
  const save=q.btn('导出记录',async()=>{
   const autorate={columns,actions,rows:[]};
   try{
    const result=await history();
    if(!Array.isArray(result.rows))throw Error();
    autorate.rows=result.rows.filter(row=>Array.isArray(row)&&row.length===columns.length&&row.every(Number.isFinite));
   }catch(e){autorate.unavailable=true;hint.textContent='设备端调速历史暂时不可用，已导出浏览器记录。'}
   const url=URL.createObjectURL(new Blob([JSON.stringify({format:'q10-ppe-84',samples:records,autorate,uplink_probe:uplinkReport},null,1)],{type:'application/json'}));
   const link=document.createElement('a');link.href=url;link.download='Q10-PPE-'+Date.now()+'.json';document.body.appendChild(link);link.click();link.remove();setTimeout(()=>URL.revokeObjectURL(url),5000);
  },true);
  save.disabled=true;
  const line=(k,v)=>E('div',{style:'display:flex;justify-content:space-between;gap:16px;padding:9px 0;border-bottom:1px solid var(--q-line);flex-wrap:wrap'},[E('span',{},[k]),E('strong',{},[v])]);
  function remember(r){records.push(r);if(records.length>360)records.shift();save.disabled=false;}
  let pending=false,timer=null;
  const background=q.btn('开启后台采样',()=>{
   if(timer!==null){clearInterval(timer);timer=null;background.textContent='开启后台采样';return;}
   background.textContent='停止后台采样';
   timer=setInterval(()=>{
    if(!title.isConnected){clearInterval(timer);timer=null;return;}
    if(document.hidden)tick(true);
   },5000);
  },false);
  async function tick(force){
   if(pending || (force!==true && typeof document!=='undefined' && document.hidden))return;
   pending=true;
   try{
    const b=await get();
    if(!Number.isFinite(b.t))throw Error('采样失败');
    const rx=delta(prev,b,'cell_rx_bytes'),uplink=uplinkDelta(prev,b),tx=uplink.total,med=delta(prev,b,'med_consumed');
    quiet=tx>0 && rx===0 && med===0 && b.up===1 ? quiet+b.t-prev.t : 0;
    const fields=(...keys)=>keys.map(k=>label(b[k])).join(' / ');
    const rat=({7:'LTE',10:'LTE',11:'NR SA',12:'NR',13:'NR NSA'})[b.act]||'—';
    const dt=prev?b.t-prev.t:0;
    const speed=n=>n==null?'—':(n*8/dt/1e6).toFixed(2);
    const version=b.lab?'PPE Lab'+b.lab:b.ppe?'PPE':'P20';
    const current={hw:delta(prev,b,'ppe_ip_bytes'),rx};
    title.textContent=version+'  ·  '+classify(b,quiet,current);
    const usb=delta(prev,b,'usb_tx_bytes'),wifi=delta(prev,b,'wifi_tx_bytes');
    const hw=delta(prev,b,'ppe_ip_bytes'),hwUsb=delta(prev,b,'usb_ip_bytes');
    const hwWifi=delta(prev,b,'wifi_ip_bytes'),hwExt=delta(prev,b,'ext_ip_bytes');
    const hwV6=delta(prev,b,'v6_ip_bytes'),hwUdp=delta(prev,b,'udp_ip_bytes');
    const inc=k=>delta(prev,b,k);
    const drops={soft:inc('soft_drop'),closed:inc('tcp_closed_drop'),drain:inc('tcp_drain_drop'),
     unsynced:inc('tail_unsynced'),expired:inc('tail_expired'),hard:inc('hard_drop'),pressure:inc('tx_pressure')};
    const waits=inc('wait_timeout'),bypass=inc('usb_sw'),stall=inc('flow_stalls');
    const group=(...values)=>values.map(label).join(' / ');
    remember(Object.assign({interval_s:dt,drop_delta:drops,wait_delta:waits,usb_sw_delta:bypass,stall_delta:stall,at:new Date().toISOString(),med_delta:med,ppe_ip_delta:hw,usb_ip_delta:hwUsb,wifi_ip_delta:hwWifi,ext_ip_delta:hwExt,rx_delta:rx,tx_delta:tx,cell_tx_delta:uplink.cell,hw_tx_delta:uplink.hardware},b));prev=b;
    hint.textContent='开机 '+Math.floor(b.t)+' 秒 · 已记录 '+records.length+' 次 · 最近 '+new Date().toLocaleTimeString();
    const rows=[
     ['蜂窝接口',label(b.dev)+' · '+(b.up===1?'已连接':b.up===0?'未连接':'未知')],
     ['基带状态 / 最近拨号结果',fields('md','result')],
     ['无线制式 / SINR / 缓存秒数',rat+' / '+label(b.sinr)+' dB / '+label(b.radio_age)],
     ['下行 / 上行  Mbps',speed(rx)+' / '+speed(tx)],
     ['上行拆分 · 接口 / 硬件 Mbps',speed(uplink.cell)+' / '+speed(uplink.hardware)],
     ['本次硬件下行 / 上行 Mbps',speed(hw)+' / '+speed(uplink.hardware)],
     ['本次软丢包 / 硬丢包 / 发送压力',group(drops.soft,drops.hard,drops.pressure)],
     ['本次 TCP 关闭 / 排空 / 未同步 / 超时',group(drops.closed,drops.drain,drops.unsynced,drops.expired)],
     ['本次等待建表超时 / USB 软件包 / 停滞',group(waits,bypass,stall)],
     ['USB / Wi-Fi 发送 Mbps',speed(usb)+' / '+speed(wifi)],
     ['USB 发送错误 / 丢弃',fields('usb_tx_errors','usb_tx_dropped')]];
    if(b.qdma){
     const u=b.qdma;
     rows.push(['硬件上行',u.enabled?(u.resident?'常驻自动选流':'限时测试'):'软件转发'],
      ['提交 / 回收 / MDMA',[u.submitted,u.reclaimed,u.mdma_seen].map(label).join(' / ')],
      ['上行在用表项 / 同时在用峰值',[u.live_bindings,u.peak_bindings].map(label).join(' / ')],
      ['哈希冲突报文 / 内存分配失败',[u.collisions,u.alloc_miss].map(label).join(' / ')],
      ['后续包 / 定时器 / 停止时确认',[u.reaped_next,u.reaped_timer,u.reaped_stop].map(label).join(' / ')],
      ['本地优先包（下载 ACK / 双向 UDP / DNS）',[u.fast_ack,u.fast_udp,u.fast_dns].map(label).join(' / ')],
      ['清理复查 / 恢复 / 超时',[u.retire_waits,u.retire_resumed,u.retire_timeout].map(label).join(' / ')],
      ['上行清理状态',u.identity_lost?'硬件配置已变更':u.recovery_wait?'等待硬件空闲':u.dirty||u.pinned?'保护暂停':u.recovered?'延迟清理完成':u.enabled?'运行中':'空闲'],
      ['待清理 / 复查次数 / 下次间隔 ms',[u.held_slots,u.retry_count,u.retry_ms].map(label).join(' / ')],
      ['PPE0 忙 / QDMA 忙 / MDMA 移动次数',[u.ppe_busy_samples,u.tx_busy_samples,u.mdma_moves].map(label).join(' / ')],
      ['MDMA 上行 CPU / DMA / 环长度',[u.rx_cpu,u.rx_dma,u.rx_count].map(label).join(' / ')],
      ['提交前绕行（PPE 忙 / 环余量不足）',[u.busy_bypass,u.ring_bypass].map(label).join(' / ')],
      ['PPE0 缓存同步 / 失败',[u.cache_syncs,u.cache_fail].map(label).join(' / ')],
      ['本轮上行候选 / 达标 / 入选',[u.candidates,u.qualified,u.selected].map(label).join(' / ')],
      ['观察期软件转发 / 重复段',[u.probation,u.duplicate].map(label).join(' / ')],
      ['候选超时重建 / 缓存替换',[u.expired,u.evicted].map(label).join(' / ')],
      ['连接校验拒绝 / 表项冲突',[u.ct_reject,u.slot_reject].map(label).join(' / ')],
      ['满槽等待连接 / 绕行报文 / 最长等待 ms',[u.full_waits,u.full_bypass,u.max_wait_ms].map(label).join(' / ')],
      ['跟踪失效 / 空闲回收',[u.ct_gone,u.idle_retired].map(label).join(' / ')],
      ['末包至发现失效最长 ms / 清表最长 μs',[u.max_gone_gap_ms,u.max_retire_us].map(label).join(' / ')],
      ['上行建表 / 清理 / 软件接续',[u.published_total,u.retired_total,u.software].map(label).join(' / ')]);
    }
    if(b.qdma_last){
     const x=b.qdma_last;
     rows.push(['上次上行异常',label(x.reason)],
      ['上次故障 MDMA 提交前 / 故障时 / 结束时',[x.fault_mdma_before,x.fault_rx_dma,x.mdma_end].map(label).join(' / ')],
      ['上次故障复查 / 已建表 / 已清理',[x.retry_count,x.published_total,x.retired_total].map(label).join(' / ')],
      ['补回收 / MDMA 后到 / 同序号重传',[x.late_reclaim,x.late_mdma,x.software_same_seq].map(label).join(' / ')],
      ['异常后等待 / 清理完成（微秒）',[x.drain_us,x.cleanup_us].map(label).join(' / ')]);
    }
    if(b.qdma_hold)rows.push(['上行暂停原因',label(b.qdma_hold)]);
    if(b.lab===84 && b.ppe) rows.push(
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
     ['主 AP 普通流量队列',b.fq_active===1?(b.fq_lowlatency?'fq_codel · 256 包 · 4 ms':'fq_codel · 512 包 · 5 ms'):b.fq_active===0?'保留原队列':'等待采样'],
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
     ['TCP 补充等待（秒）',label(b.tcp_grace)],
     ['延长等待 / 成功建表 / 再次超时 / 取消',fields('wait_extended','wait_bound','wait_expired','wait_aborted')],
     ['建表超时 TCP / UDP / 通道切换取消',fields('tcp_timeout','udp_timeout','wait_generation')],
     ['等待超时 / 取消 / 表项失效 / 活跃时回退',fields('wait_timeout','wait_cancel','bound_lost','established_return')],
     ['上行观察包 / 大流量优先转软件次数',fields('up_seen','up_sw')],
     ['TCP 检查次数 / 未找到连接 / 连接不符',fields('tcp_checks','ct_lookup','ct_tuple')],
     ['尝试建表 / 驱动拒绝 / 表项状态变化',fields('attempted','bind_reject','state_miss')],
     ['网桥达标 / 符合条件 / 地址未确认',fields('rate_hits','eligible','peer_fail')]);
    if(b.lab===84 && (b.edma_drops || b.tail_queued))rows.push(
     ['最近一次尾包或丢包',b.last_late?'延迟包入队':'拒收'],
     ['硬件表项 / 连接状态 / TCP 标志',(['无效','未绑定','已绑定','FIN'][b.last_foe]||'未知')+' / '+(b.last_tcp===255?'未知':label(b.last_tcp))+' / '+(b.last_tcp===255?'未知':label(b.last_flags))],
     ['原因码 / 来源端口 / 包长',fields('last_crsn','last_sp','last_len')],
     ['队列 / 描述符 / 表项编号',fields('last_ring','last_idx','last_key')]);
    if(b.lab===84)rows.push(['UDP 拒收 · 零校验和 / 长度异常',fields('udp_zero_reject','udp_length_reject')],
     ['IPv4 跟踪缺失 · 撤表 / 尾包丢弃',fields('ct4_retired','ct4_drained')],
     ['IPv6 跟踪缺失 · 撤表 / 尾包丢弃',fields('ct6_retired','ct6_drained')],
     ['累计 TCP 关闭后丢弃 / 跟踪释放后丢弃',fields('tcp_closed_drop','tcp_drain_drop')],
     ['收尾控制包 / 未同步 / 超时 / 超额',fields('tail_control','tail_unsynced','tail_expired','tail_limit')],
     ['发送异常 / 进入冷却次数',fields('tx_pressure','recoveries_started')],
     ['冷却原因 · 发送压力 / 连续异常',fields('cooldown_tx','cooldown_burst')],
     ['首次拒收原因',reason(b.first_code)],['首次路径 / 包长 / 表项 / 剩余额度',fields('first_path','first_len','first_key','first_remaining')],
     ['最近拒收原因',reason(b.drop_code)],['最近拒收路径 / TCP 状态 / 包长',fields('drop_path','drop_tcp','drop_len')],['最近拒收表项 / 剩余额度',fields('drop_key','drop_remaining')]);
    if(b.lab===84)rows.unshift(['允许新增绑定',b.binding_enabled&&!b.paused?'是':'否'],['等待建表 / 回退软件 / 冲突',fields('sw_wait','sw_return','sw_conflict')]);
    if(b.lab>=6)rows.push(['SSR0 PIT 写 / 读',fields('ssr0_wr','ssr0_rd')],['SSR1 写 / 读',fields('ssr1_wr','ssr1_rd')],['BAT 写 / 读',fields('bat_wr','bat_rd')]);
    if(b.sqm_state)rows.unshift(['整形状态 · 下行 / 上行 kbit/s',(b.sqm_state==='hybrid'?'智能 CAKE':b.sqm_state)+' · '+fields('down_kbit','up_kbit')]);
    if(b.ar_down){
     rows.unshift(['调速 · 下行 / 上行',actions[b.ar_down_state]+' / '+actions[b.ar_up_state]],
       ['调速上限 kbit/s · '+(b.ar_source&1?'下行 AMBR':'下行兜底')+' / '+(b.ar_source&2?'上行 AMBR':'上行兜底'),fields('ar_dl_cap','ar_ul_cap')],
       ['近期稳定吞吐 · 下行 / 上行 kbit/s',fields('ar_dl_ok','ar_ul_ok')],
       ['拥堵边界估计 · 下行 / 上行 kbit/s（0 为未知）',fields('ar_dl_hi','ar_ul_hi')],
       ['公网 / 基线 / 额外延迟（ms）',b.ar_peers>=2?fields('ar_rtt','ar_base','ar_extra'):'等待探测'],
       ['探测网络 / 有效目标','IPv'+(b.ar_v6?6:4)+' / '+b.ar_peers+' 个'],
       ['实际下行 / 上行 kbit/s',fields('ar_rx','ar_tx')]);
    }
    if(b.sqm_state==='hybrid')rows.unshift(
     ['CAKE 下行 · 字节 / 包 / 丢弃 / 积压包数',fields('cake_down_bytes','cake_down_packets','cake_down_drops','cake_down_backlog')],
     ['CAKE 上行 · 字节 / 包 / 丢弃 / 积压包数',fields('cake_up_bytes','cake_up_packets','cake_up_drops','cake_up_backlog')]);
    if(watchingUplink)await refreshUplink();
    body.replaceChildren(...rows.map(a=>line(...a)));
    recent.replaceChildren(...records.slice(-6).reverse().map(r=>line(r.at.slice(11,19)+' UTC',r.gap?'管理连接中断':'MED +'+label(r.med_delta)+'  ·  RX '+label(r.rx_delta)+' B')));
   }catch(e){prev=null;quiet=0;remember({at:new Date().toISOString(),gap:true});title.textContent='未取到数据，等待重连';hint.textContent='下方保留上次成功读数。可先导出已有记录。';}finally{pending=false}
  }
  poll.add(tick,5);
  return q.page('PPE 诊断',[
   q.panel('采样状态',[title,hint,link,q.note('“本次”为相邻采样差值。关闭连接后的迟到包可能被主动丢弃。上行合计包含蜂窝接口发送量和同通道硬件上行。切换接口或重载模块后首个间隔显示为 —。蜂窝下行已包含 PPE 的 IP 字节。IPv6 和 UDP 可重叠。重复序号或 ACK 仅供排查。记录每 5 秒采样，最多保留 360 次。')],save),

   q.panel('后台采样',[q.note('智能模式每半秒记录一次，保留最近 360 条，包含蜂窝入口速率、双向队列丢弃计数和降速保护标记，导出时自动附带，重启后清空。其他诊断数据由浏览器采集，切到后台可能受限。')],background),
   q.panel('上行探测',[
    q.note('上行探测记录软件发送时的候选、匹配及原厂 GMAC 入口状态。开启后用客户端上传 TCP 流量。'),
    probeStatus, q.tools([startProbe,loadProbe]), probeResult
   ]),
   q.panel('实时计数',[body]),
   q.panel('最近采样',[recent,q.note('每 5 秒采样一次。入队不等于客户端收包成功，测试文件请同时核对哈希。')])
  ]);
 }
});
