const fs=require('fs'),assert=require('assert').strict,path=require('path');
const dir=process.argv[2],load=f=>fs.readFileSync(path.join(dir,f),'utf8').replace(/^\uFEFF/,'');
const data=load('01-luci.jsonl').trim().split('\n').map(line=>JSON.parse(line));
async function test(name){
 const code=fs.readFileSync('out/lab71/views/ppe.js','utf8');
 let tick,input,cards={};
 function E(tag,attr,children){return {tag,children,replaceChildren(...v){this.children=v}}}
 const q={note:E,tools:E,btn:E,page:E,panel(title,items){cards[title]=items}};
 const screen=new Function('view','rpc','q','poll','L','E',code)({extend:x=>x},{declare:()=>async()=>input},q,{add:f=>{tick=f}}, {url:x=>x}, E);
 screen.render();
 const sample=async b=>{
  input={...b,lab:71,ppe:1,tcp_grace:3,wait_extended:4,wait_bound:2,wait_expired:1,wait_aborted:1};await tick();
  assert(!cards['采样状态'][0].textContent.includes('未取到'));
  return Object.fromEntries(cards['实时计数'][0].children.map(row=>row.children.map(cell=>cell.children[0])));
 };
 let count=0,rearmed=0,drop=0,example;
 for(let i=0;i<data.length;i+=3){
  const b=data[i],row=await sample(b);
  assert.equal(row['延长等待 / 成功建表 / 再次超时 / 取消'],'4 / 2 / 1 / 1');if(!i)continue;
  const a=data[i-3],dt=b.t-a.t,cell=b.cell_tx_bytes-a.cell_tx_bytes,hw=b.qdma.mdma2_bytes-a.qdma.mdma2_bytes;
  const speed=n=>(8e-6*n/dt).toFixed(2);
  assert.equal(row['上行拆分 · 接口 / 硬件 Mbps'],speed(cell)+' / '+speed(hw));
  assert.equal(row['下行 / 上行  Mbps'],speed(b.cell_rx_bytes-a.cell_rx_bytes)+' / '+speed(cell+hw));
  if(!example)example={dt:dt.toFixed(2),cell,hw,mbps:speed(cell+hw)};
  if(b.qdma.submitted<a.qdma.submitted)rearmed++;
  if(name==='after'){
   const soft=b.soft_drop-a.soft_drop;drop+=soft;
   assert.equal(row['本次软丢包 / 硬丢包 / 发送压力'],soft+' / 0 / 0');
  }
  count++;
 }
 assert(rearmed>0);
 const b=JSON.parse(load('06-sample.txt'));
 await sample(b);
 const next={...b,t:b.t+5,cell_rx_bytes:b.cell_rx_bytes+1000000,drop_code:14};
 const rows=await sample(next);
 if(name==='after'){
  assert(cards['采样状态'][0].textContent.includes('未命中'));
  assert.equal(rows['最近拒收原因'],'切换软件转发时迟到');
  await sample({...next,t:b.t+10,ppe_mode:'no_rx',paused:1});
  assert(cards['采样状态'][0].textContent.includes('重试'));
 }
 console.log(name,JSON.stringify({count,rearmed,drop,example}));
}
test('after').catch(e=>{console.error(e);process.exitCode=1});
