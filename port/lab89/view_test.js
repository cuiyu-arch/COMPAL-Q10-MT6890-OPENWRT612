// Small LuCI harness exercising the actual UCI mapping, status and exports.
const fs=require('node:fs'), assert=require('node:assert/strict');
const options={}, buttons={}, tabs={}, labels=[];
const model={defaults:{flow_offloading:'1'},q10ppe:{enabled:'1',sqm:'0',uplink:'1'}};
const uci={
 sections:()=>[{'.name':'defaults'}],
 set:(config,id,k,v)=>model[id][k]=v,
 get:(config,id,k)=>k==null?model[id]:model[id][k]
};
class Map {
 section(){return this;}
 option(_,k,title,description){
  return options[k]={description,values:[],value(id,text){this.values.push([id,text]);},deps:[],depends(key,v){this.deps.push(v);},formvalue(){return this.val;}};
 }
 render(){return {};}
}
const E=(tag,attrs,children)=>{
 const node={isConnected:true,children,appendChild(){},replaceChildren(...v){this.children=v;},click(){},remove(){}};
 if(tag==='p')labels.push(node);
 return node;
};
const document={hidden:false,createElement:E,body:E()};
let state={t:100,lab:89,result:'applied',target:'hybrid',ppe:1,mode:'active',binding_enabled:1,active:1,sqm:'hybrid',sqm_state:'hybrid',down_kbit:160000,up_kbit:28000,fq_active:1,fq_lowlatency:1,cake_down_packets:251};
let timer,blob;
function page(name){
 const ctx={view:{extend:v=>v},rpc:{declare:({method})=>async()=>method==='ar_history'?{rows:[Array(54).fill(0),[1,2]]}:state},poll:{add:fn=>tabs[name]=fn},form:{Map},uci,E,L:{url:v=>v},document,
 q:{btn:(text,fn)=>buttons[text]={fn},note:E,panel:E,tools:E,page:E},
 setInterval:fn=>{timer=fn;return 1;}, clearInterval:()=>{timer=null;},
 URL:{createObjectURL:b=>{blob=b;},revokeObjectURL(){}}};
 return Function(...Object.keys(ctx),fs.readFileSync(process.argv[2]+'/www/luci-static/resources/view/q10/'+name+'.js','utf8'))(...Object.values(ctx));
}
(async()=>{
 await page('flow').render();
 const opt=options.q10mode;
 assert.equal(opt.cfgvalue('defaults'),'ppe');
 assert.deepEqual(opt.values.map(o=>o[0]),['off','sw','sqm','ppe','hybrid']);
 assert.deepEqual(opt.values.map(o=>o[1]),['关闭','软件流量卸载','软件低延迟（CAKE）','极速硬件流量卸载','智能硬件流量卸载']);
 assert.match(opt.description,/无需重启.*硬件模式启用 PPE/);
 assert.ok(options.q10_uplink.description.length<30);
 assert.deepEqual(options.q10_uplink.deps,['ppe']);
 assert.ok(opt.description.length<90);
 assert.match(labels[0].textContent,/等待调速器/);
 Object.assign(state,{ar_down:119500,ar_up:32600,ar_down_state:3,ar_up_state:4,ar_rx:112100,ar_tx:27300,ar_peers:3,ar_rtt:65,ar_base:19,ar_extra:46});
 Object.assign(state,{ar_dl_cap:1000000,ar_ul_cap:300000,ar_source:1,ar_dl_ok:170000,ar_ul_ok:29000});
 await tabs.flow();
 assert.match(labels[0].textContent,/119.50.*降速.*32.60.*提速.*PPE 已启用/);
 state.ar_down_state=23;await tabs.flow();
 assert.match(labels[0].textContent,/双向负载保护/);
 state.ar_down_state=3;await tabs.flow();
 assert.match(labels[2].textContent,/额外 46 ms/);
 assert.match(labels[3].textContent,/AMBR.*300 Mbps.*兜底.*170.00/);
 state.paused=1;await tabs.flow();
 assert(!labels[0].textContent.includes('PPE 已启用'));
 for(const [name,sqm,enabled,fw] of [['hybrid','2','1','1'],['sqm','1','0','0'],['off','0','0','0'],['sw','0','0','1'],['ppe','0','1','1']]){
  if(name!=='ppe')model.q10ppe.uplink='1';
  opt.val=name;opt.write('defaults',name);
  assert.equal(opt.cfgvalue('defaults'),name);
  assert.equal(model.q10ppe.sqm,sqm);
  assert.equal(model.q10ppe.enabled,enabled);
  assert.equal(model.defaults.flow_offloading,fw);
  assert.equal(model.defaults.flow_offloading_hw,'0');
  assert.equal(model.q10ppe.uplink,'0');
 }
 for(const result of ['handoff_retry','cleanup_failed','firewall','stale']){
  Object.assign(state,{paused:0,result});
  await tabs.flow();assert(!labels[0].textContent.includes('已生效'));
 }
 Object.assign(state,{result:'applied'});
 for(const k of ['down','up','percent']){
  assert.deepEqual(options['q10_'+k].deps,['sqm']);
  assert.notEqual(options['q10_'+k].validate('',0),true);
 }
 page('ppe').render();await tabs.ppe();
 document.hidden=true;await tabs.ppe();buttons['开启后台采样'].fn();
 state={...state,t:105,cake_down_packets:390};timer();
 await new Promise(resolve=>setImmediate(resolve));
 buttons['开启后台采样'].fn();assert.equal(timer,null);
 await buttons['导出记录'].fn();
 const data=JSON.parse(await blob.text());
 assert.equal(data.autorate.rows.length,1);
 assert.equal(data.autorate.columns.length,54);
 assert.equal(data.autorate.columns[46],'down_memory_drops');
 assert.equal(data.autorate.columns[53],'wifi_drops');
 assert.equal(data.autorate.columns[44],'down_backlog_ms');
 assert.equal(data.autorate.actions[22],'下行试探提速');
 assert.equal(data.autorate.actions[23],'双向负载保护');
 assert.equal(data.autorate.columns[25],'cell_rx_kbit');
 assert.equal(data.autorate.columns[31],'up_large_payload_kbit');
 assert.equal(data.autorate.columns[37],'wifi_overlimit');
 assert.equal(data.autorate.actions[19],'无线拥堵回调');
 assert.equal(data.autorate.actions[16],'轻载回升');
 assert.equal(data.autorate.actions[13],'二分探测');
 assert.equal(data.format,'q10-ppe-89');
 assert.equal(data.samples.length,2);
 assert.equal(data.samples[1].interval_s,5);
 assert.equal(data.samples[1].cake_down_packets,390);
 assert.equal(data.samples[1].ar_down,119500);
 assert.equal(data.samples[1].ar_extra,46);
 console.log('PASS LuCI mode mapping, status, background sampling and export');
})().catch(e=>{console.error(e);process.exitCode=1;});
