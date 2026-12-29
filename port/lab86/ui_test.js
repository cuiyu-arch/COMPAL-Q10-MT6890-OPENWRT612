// Check the actual scripts embedded in the UBI, without a live router.
const fs=require('node:fs'), assert=require('node:assert/strict');
const base=process.argv[2], web=base+'/www/luci-static/resources/';
const read=p=>fs.readFileSync(web+p+'.js','utf8');
const baseclass={extend:x=>x}, rpc={declare:()=>async()=>({})};
const L={url:x=>'/cgi-bin/luci/'+x,isObject:x=>x&&typeof x==='object',loaded:true,env:{sessionid:'abc'}};
function E(tag,attrs={},kids=[]) {
 return {tag,attrs,children:Array.isArray(kids)?kids.slice():[kids],textContent:'',
   setAttribute(){},appendChild(c){this.children.push(c);this.lastChild=c;},
   style:{setProperty(){}},classList:{add(){}}};
}
function text(e){
 if(!e||typeof e!=='object')return ''+(e??'');
 return e.textContent||e.children.map(text).join(' ');
}
function run(name,local={}) {
 const binds={baseclass,rpc,E,L,_:x=>x,...local};
 return Function(...Object.keys(binds),read(name))(...Object.values(binds));
}
async function header() {
 let bar,phone,radio;
 const anchor={parentNode:{matches:()=>false,insertBefore:v=>bar=v}};
 const doc={head:E('head'),createElementNS:(_ns,tag)=>E(tag),getElementById:id=>id==='indicators'?anchor:null,
  addEventListener(){},readyState:'complete'};
 run('q10-phone-header',{document:doc,window:{addEventListener(){}},location:{pathname:'/cgi-bin/luci/admin/status/overview'},
  poll:{add(fn,sec){if(sec===10)phone=fn;}},
  rpc:{declare:({method})=>async()=>method==='phone'?radio||{}:{}},
  localStorage:{getItem:()=>null}});
 await new Promise(r=>setImmediate(r));
 for (const tech of ['NR','NR SA','NR NSA','LTE','未注册']) {
  radio={ready:true,ims:{registered:true,voice:true},technology:tech,rsrp:-91};
  await phone();
  assert.equal(bar.children[0].children[0].textContent,tech.startsWith('NR')?'5G':tech);
  assert.equal(bar.children[1].children[1].textContent,'语音');
  assert.equal(radio.technology,tech);
 }
 radio.ims.voice=false;await phone();assert.equal(bar.children[1].children[1].textContent,'IMS 短信');
}
function welcome() {
 let count=0,showing=false,content,hidden=false,wait;
 const storage=()=>{const values={};return {getItem:k=>values[k],setItem:(k,v)=>values[k]=v};};
 const ctx={document:{cookie:'',body:{classList:{contains:()=>showing}}},
   localStorage:storage(),sessionStorage:storage(),
   MutationObserver:class{constructor(fn){wait=fn;} observe(){} disconnect(){}},
   ui:{showModal(_t,items){count++;content=items;},hideModal(){hidden=true;}}};
 const show=()=>run('q10-feedback',ctx);
 L.env.sessionid=null;show();assert.equal(count,0);
 L.env.sessionid='abc';showing=true;show();assert.equal(count,0);
 showing=false;wait();assert.equal(count,1);
 const words=content.map(text).join('');
 assert.match(words,/您正在使用测试版本.*状态 → 系统日志.*系统日志、内核日志一并发给开发者.*只会抱怨问题将永远不会得到修复/);
 assert.equal(content[0].children[1].attrs.href,L.url('admin/status/logs/syslog'));
 content[2].children[0].attrs.click();assert.ok(hidden);
 show();assert.equal(count,1);
 ctx.localStorage={getItem(){throw Error('blocked')},setItem(){throw Error('blocked')}};
 show();assert.equal(count,2);content[0].children[1].attrs.click();show();assert.equal(count,2);
}
async function simCheck(){
 const buttons={}, polls=[], calls=[];
 const q={btn:(label,fn)=>buttons[label]={fn,style:{setProperty(n,v){this[n]=v;}}},
  tools:x=>x,note:()=>({}),page:(_t,c)=>c,panel:(_t,c)=>c};
 let sample={format:'q10-sim-86',current:{uptime_s:70,gpio83:1,vsim1_en:1,vsim1_stb:1,eint_loaded:1,eint_query_mask:127},
  pending:{uptime_s:7,gpio83:0,vsim1_en:0,vsim1_stb:0,eint_loaded:1,eint_query_mask:0}};
 let blob;
 const ctx={view:baseclass,q,poll:{add:(fn,s)=>polls.push(s)},ui:{},
  rpc:{declare:({method})=>async()=>{calls.push(method);return method==='sim_diag'?sample:{};}},
  URL:{createObjectURL:b=>{blob=b;return 'blob:local';},revokeObjectURL(){}},
  document:{createElement:()=>({click(){},remove(){}}),body:{appendChild(){}}},
  setTimeout:f=>f()};
 const page=run('view/q10/overview',ctx).render({usb_mode:'auto',data_enabled:true});
 const read=buttons['SIM 诊断'],dl=buttons['导出 SIM 诊断'],output=page[0].at(-1);
 assert.deepEqual(calls,['usb_status']);assert.deepEqual(polls,[30,5]);
 assert.equal(dl.style.display,'none');
 await read.fn();assert.match(output.textContent,/GPIO83 高.*VSIM1 使能.*基带已查询/);
 assert.match(output.textContent,/等待识别.*GPIO83 低.*VSIM1 关闭.*暂未见查询/);
 assert.equal(dl.style.display,'inline-flex');dl.fn();assert.deepEqual(JSON.parse(await blob.text()),sample);
 sample={format:'q10-sim-86',current:{gpio83:-1,vsim1_en:-1,vsim1_stb:-1,eint_loaded:-1,eint_query_mask:-1}};
 await read.fn();assert.match(output.textContent,/GPIO83 未知.*VSIM1 未知/);
 sample={};await read.fn();assert.equal(dl.style.display,'none');assert.equal(read.disabled,false);
 assert.deepEqual(calls,['usb_status','sim_diag','sim_diag','sim_diag']);
 console.log('PASS SIM on-demand view, fault snapshot, export, unknown state and retry');
}
async function main(){
 for(const path of ['view/q10/about','view/q10/overview','view/system/system','view/status/syslog','view/status/dmesg'])
  new Function(read(path));
 const system=run('view/status/include/10_system',{uci:{get(){}}});
 const s=text(system.render([{kernel:'Lab86',release:{description:'OpenWrt'}},{},{},0,{}, {current_mhz:1984}, {},{system_lab:'Lab86'}]));
 assert.match(s,/CPU 频率 1984 MHz/);assert.match(s,/Lab86 · OpenWrt/);assert.doesNotMatch(s,/实测频率/);
 const ports=run('view/status/include/29_ports',{summary:{reader:()=>()=>{}}});
 const p=text(ports.render({mode:'host',ports:[{driver:'r8152',name:'eth1',bridge:'br-lan'}],wifi5:'A',wifi2:'B',sw:7,hw:3,stats_age:2,age:1}));
 assert.doesNotMatch(p,/功率/);assert.match(p,/r8152.*已加入 LAN.*软件卸载 7/);
 const usb=read('view/q10/overview');
 assert.match(usb,/更改模式需要重启一次，支持 RTL8150\/8152\/8153\/8156、ASIX、LAN78xx、SMSC、SR9700\/9800、AQC111 系列网卡。/);
 assert.doesNotMatch(usb,/普通版自动模式下|P16 直供电版不支持外接网卡|支持支持/);
 assert.match(usb,/MTU3 /);assert.match(usb,/已识别 USB 设备/);assert.match(usb,/导出 USB 诊断/);
 assert.match(read('view/q10/flow'),/E\('details'.+[\s\S]+详细统计/);
 assert.doesNotMatch(read('view/q10/ppe'),/临时诊断落盘/);
 await header();welcome();await simCheck();
 console.log('PASS overview, ports, network labels, USB diagnostics and one-time feedback dialog');
}
main().catch(e=>{console.error(e);process.exitCode=1;});
