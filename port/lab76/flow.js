'use strict';
'require view';
'require rpc';
'require poll';
'require form';
'require uci';

const messages={
 alternate:'蜂窝接口已切换，当前仅支持 ccmni2 或 ccmni3，双栈接口不一致时暂停新增 PPE 绑定',
 modem:'检测到基带异常，已暂停 PPE，请用 FW4 复测',
 proxy:'OpenClash 已开启，暂停新增 PPE 绑定，已有连接需等关闭或老化',
 flow_stall:'已有连接持续重复确认，暂停新绑定约 30 秒后重试',
 wait_stall:'多条连接等待超时且未见硬件回包，约 30 秒后重试',
 warmup:'等待基带流量就绪',link:'等待蜂窝网络和局域网就绪',starting:'正在启动 PPE',
 driver:'驱动异常，已停止新增硬件绑定',no_rx:'绑定后未见硬件回包，30 至 60 秒后自动重试',stalled:'多次未见硬件回包，已回退软件，约 120 秒后自动重试',
 crash:'检测到上次内核异常，本次启动暂停 PPE',missing:'未检测到 Lab76 驱动',
 retry:'驱动暂未就绪，正在重试',firewall:'软件流表未就绪，PPE 已暂停',
 stopped:'PPE 管理服务已停止',cooldown:'暂用软件卸载，冷却后自动检查并恢复'
};
function describe(v){
 if(v.sqm==='active')return '软件低延迟 · CAKE 正在整形　↓ '+(v.down_kbit/1000).toFixed(2)+' / ↑ '+(v.up_kbit/1000).toFixed(2)+' Mbps　·　留白 '+(100-v.percent)+'%';
 if(v.sqm==='hybrid'){
  if(!v.ar_down || !v.ar_up)return '智能低延迟 · 等待调速器数据 · '+acceleration(v);
  const action=['学习基线','空闲','保持','降速','提速','探测不足，暂停调整','探测缺失，参考历史','调速失败','快速恢复','拥堵降速','持续高延迟保护','稳定速率保护','按实测收敛','二分探测','更新上限'];
  const rate=(k,s)=>(k/1000).toFixed(2)+' Mbps（'+(action[s]||'等待')+'）';
  return '智能 CAKE 上限 · ↓ '+rate(v.ar_down,v.ar_down_state)+' / ↑ '+rate(v.ar_up,v.ar_up_state)+' · '+acceleration(v);
 }
 if(v.sqm && v.sqm!=='off')return 'CAKE 未生效 · '+({waiting:'等待可用的蜂窝接口及网桥',draining:'等待硬件上行退出并回收队列',occupied:'已有其他队列，未覆盖',invalid:'请填写实测带宽及比例',conflict:'请检查加速模式与防火墙设置',cleanup_failed:'队列清理失败，请检查系统日志'}[v.sqm]||'队列设置失败，请查看系统日志')+' · '+acceleration(v);
 return acceleration(v);
}
function acceleration(v){
 const sw=!v.active?'软件流表未建立':v.flags?'fw4 已请求原生硬件卸载':'软件流量卸载可用';
 if(v.lab===76 && v.binding_enabled && !v.paused && !v.hard_drop && v.mode==='active')
  return 'PPE 已启用'+([2,3].includes(v.wan_channel)?' · ccmni'+v.wan_channel:'')+' · 其他连接可用软件卸载';
 if(v.mode==='disabled')return v.active?sw:'流量卸载已关闭';
 if(v.hard_drop)return '驱动异常，已停止新增硬件绑定 · '+sw;
 return (messages[v.mode]||'等待 PPE 状态更新')+' · '+sw;
}
return view.extend({
 load(){return uci.load('firewall')},
 async render(){
  const d=uci.sections('firewall','defaults')[0];
  if(!d)throw new Error('找不到防火墙默认设置');
  const m=new form.Map('firewall','流量加速','选择模式后保存并应用。卸载可能影响代理、限速和流量统计。');
  const s=m.section(form.NamedSection,d['.name'],'defaults','转发模式');
  const o=s.option(form.ListValue,'q10mode','流量卸载');
  o.value('off','关闭');
  o.value('sw','软件流量卸载');
  o.value('sqm','软件低延迟（CAKE）');
  o.value('ppe','Q10 PPE 硬件加速（自动回退软件）');
  o.value('hybrid','PPE 智能低延迟（快速调速，实验）');
  o.description='智能模式保留 PPE 下行，关闭常驻硬件上行。以基带报告的 AMBR 为上限，缺失方向按下行 1000、上行 300 Mbps 兜底。根据实际负载和三个公网地址的 Ping 调节双向 CAKE。提速更快，网络波动时延迟可能短暂升高。本机到 LAN 的流量共享下行限额。软件 CAKE 仍使用手填带宽。切换后请重建连接。OpenClash 开启时暂停新增 PPE 绑定。';
  o.cfgvalue=id=>uci.get('firewall','q10ppe','sqm')==='2'?'hybrid':uci.get('firewall','q10ppe','sqm')==='1'?'sqm':uci.get('firewall',id,'flow_offloading')!=='1'?'off':
    uci.get('firewall','q10ppe','enabled')==='1'?'ppe':'sw';
  const section=()=>uci.get('firewall','q10ppe')?'q10ppe':uci.add('firewall','q10_ppe','q10ppe');
  o.write=(id,val)=>{
   if(!['off','sw','sqm','ppe','hybrid'].includes(val))throw new Error('未知的加速模式');
   const sid=section();
   uci.set('firewall',sid,'sqm',val==='hybrid'?'2':val==='sqm'?'1':'0');
   uci.set('firewall',sid,'enabled',val==='ppe'||val==='hybrid'?'1':'0');
   if(val==='hybrid')uci.set('firewall',sid,'uplink','0');
   uci.set('firewall',id,'flow_offloading',val==='off'||val==='sqm'?'0':'1');
   uci.set('firewall',id,'flow_offloading_hw','0');
  };
  const uplink=s.option(form.Flag,'q10_uplink','常驻硬件上行（实验）','持续上传的 IPv4 TCP 443 连接按需建表。哈希冲突时该连接走软件。优先转发下载确认包及符合条件的双向 UDP 小包。2 秒内至少 4 个有效数据段，累计达到 4 KiB 后入选。异常时回退软件，服务持续检查状态。关闭时仍可使用限时测试。');
  uplink.depends('q10mode','ppe');uplink.rmempty=false;uplink.retain=true;
  uplink.cfgvalue=()=>uci.get('firewall','q10ppe','uplink')==='1'?'1':'0';
  uplink.write=(id,val)=>uci.set('firewall',section(),'uplink',o.formvalue(id)==='ppe'&&val==='1'?'1':'0');
  for(const [k,title,min,max,desc] of [
   ['down','实测下载带宽（Mbps）',1,2500,'填入未开启整形时的稳定下行速度，蜂窝波动大时取较低值。'],
   ['up','实测上传带宽（Mbps）',1,2500,'填入未开启整形时的稳定上行速度。'],
   ['percent','带宽使用比例（%）',50,100,'上下行分别按此比例限速。默认 90%，留白 10%。实际带宽低于设定值时可继续下调。']
  ]){
   const item=s.option(form.Value,'q10_'+k,title,desc);
   item.depends('q10mode','sqm');item.rmempty=false;item.retain=true;
   item.datatype='range('+min+','+max+')';
   item.placeholder=k==='percent'?'90':'请先测速';
   item.cfgvalue=()=>uci.get('firewall','q10ppe',k)??(k==='percent'?'90':null);
   item.validate=(id,v)=>/^[1-9][0-9]*$/.test(v)&&+v>=min&&+v<=max?true:'请输入 '+min+' 至 '+max+' 的整数';
   item.write=(id,v)=>uci.set('firewall',section(),k,String(+v));
  }
  const summary=E('p'),detail=E('p'),smart=E('p'),limits=E('p');
  const stats=E('div',{style:'display:grid;grid-template-columns:repeat(auto-fit,minmax(145px,1fr));gap:12px;margin:16px 0'});
  const counters=[
   ['跟踪连接','all'],['软件卸载连接','soft'],['fw4 硬件连接','hard'],
   ['PPE 累计绑定','bind_transitions'],['USB 累计绑定','usb_bound'],['Wi-Fi 累计绑定','wifi_bound'],
   ['外接网卡绑定','ext_bound'],['UDP 绑定','udp_bound'],['IPv6 绑定','v6_bound'],
   ['外接网卡入队','ext_queued'],['UDP 入队','udp_queued'],['IPv6 入队','v6_queued'],
   ['UDP 延长观察','udp_grace'],['UDP 回包间断','udp_gaps'],['TCP 重试次数','tcp_retry'],['TCP 重新绑定','tcp_rebound'],['重试后转软件','retry_sw'],
   ['上行优先转软件','up_sw'],['EDMA 收包','edma_rx'],['尾包入队','tail_queued'],['EDMA 丢弃','edma_drops'],
   ['PPE 下行 MiB','ppe_ip_bytes'],['尾包 ACK 入队','tail_ack_ok'],['超出旧窗口入队','tail_extended'],
   ['上行候选','qdma_candidates'],['达到上传门槛','qdma_qualified'],
   ['满槽等待','qdma_full_waits'],['上行失效连接','qdma_ct_gone'],
   ['连接停滞事件','flow_stalls'],['临时拒收','soft_drop'],['进入冷却次数','recoveries_started'],['锁定错误','hard_drop']
  ].map(([label,key])=>{
   const num=E('strong',{style:'display:block;font-size:1.55em;line-height:1.6'},['—']);
   stats.appendChild(E('div',{style:'border:1px solid #8885;border-radius:10px;padding:14px'},[label,num]));
   return [key,num];
  });
  const format=n=>Number.isFinite(n)&&n>=0?n.toLocaleString():'—';
  const read=rpc.declare({object:'q10',method:'flow_summary',expect:{}});
  let busy=false;
  const update=async()=>{
   if(busy || (typeof document!=='undefined' && document.hidden))return;
   busy=true;
   try{
    const v=await read();
    if(!Number.isFinite(v.active))throw Error('状态暂不可用');
    summary.textContent=describe(v);
    smart.hidden=v.sqm!=='hybrid'||!v.ar_down;
    limits.hidden=smart.hidden||!v.ar_dl_cap;
    if(!limits.hidden){
     const cap=(k,mask)=>(k/1000).toLocaleString()+' Mbps（'+((v.ar_source&mask)?'AMBR':'兜底')+'）';
     limits.textContent='调速范围上限　↓ '+cap(v.ar_dl_cap,1)+' / ↑ '+cap(v.ar_ul_cap,2)+'　·　近期稳定吞吐 ↓ '+(v.ar_dl_ok/1000).toFixed(2)+' / ↑ '+(v.ar_ul_ok/1000).toFixed(2)+' Mbps';
    }
    if(!smart.hidden){
     const delay=v.ar_peers>=2?'公网 '+v.ar_rtt+' ms · 基线 '+v.ar_base+' ms · 额外 '+v.ar_extra+' ms':'等待至少 2 个有效探测点';
     smart.textContent=delay+' · IPv'+(v.ar_v6?6:4)+' 有效 '+v.ar_peers+'/3 · 实际流量 ↓ '+(v.ar_rx/1000).toFixed(2)+' / ↑ '+(v.ar_tx/1000).toFixed(2)+' Mbps';
    }
    if(v.qdma_enabled)summary.textContent+=' · '+(v.qdma_resident?'常驻上行已开启':'上行测试中')+' · 本轮提交 / 回收 / MDMA '+[v.qdma_submitted,v.qdma_reclaimed,v.qdma_mdma_seen].map(format).join(' / ');
    else if(v.qdma_dirty||v.qdma_pinned)summary.textContent+=' · 上行清理未确认，已回退软件';
    else if(v.qdma_hold)summary.textContent+=' · 上行已暂停，请检查诊断记录';
    else if(uci.get('firewall','q10ppe','uplink')==='1'&&v.mode==='active')summary.textContent+=' · 等待上行启动或恢复';
    detail.textContent='策略 '+format(v.profile)+'　·　TCP / UDP 老化 '+format(v.tcp_age)+' / '+format(v.udp_age)+' 秒　·　流表接口　'+(v.devs||'—')+'　·　建表等待超时 '+format(v.wait_timeout)+'　·　冲突转软件 '+format(v.sw_conflict);
    counters.forEach(([key,num])=>{num.textContent=key==='ppe_ip_bytes'&&Number.isFinite(v[key])?(v[key]/1048576).toFixed(2):format(v[key])});
   }catch(e){summary.textContent='暂无法读取，保留上次数据'}finally{busy=false}
  };
  await update();poll.add(update,5);
  return E('div',{},[await m.render(),E('div',{class:'cbi-section'},[
   E('h3',{},['运行状态']),summary,smart,limits,stats,detail,
   E('p',{},['每 5 秒更新。下行 PPE 计数从开机起累计，上行选流计数在每次恢复后重置，fw4 计数显示当前连接。协议和接口统计可重叠。蜂窝流量已包含 PPE 下行。暂停新增绑定后，旧连接仍可能走硬件。']),
   E('a',{href:L.url('admin/system/q10-ppe')},['查看 PPE 诊断与导出记录 →'])
  ])]);
 }
});
