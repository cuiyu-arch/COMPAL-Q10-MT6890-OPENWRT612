// Run the packaged LuCI code against real samples. No network or browser required.
const fs=require('fs'),assert=require('assert').strict,path=require('path');
const views=path.resolve(__dirname,'../../out/lab70/views');
const dir=process.argv[2];
const read=k=>JSON.parse(fs.readFileSync(path.join(dir,k+'.txt'),'utf8'));
for(const name of ['flow','ppe','about','10_system'])
 new Function(fs.readFileSync(path.join(views,name+'.js'),'utf8'));
const code=fs.readFileSync(path.join(views,'ppe.js'),'utf8');
assert(code.includes("format:'q10-ppe-70'"));
const delta=new Function(code.slice(code.indexOf('function delta('),code.indexOf('function label('))+';return uplinkDelta')();
const a=read('08-rpc-start'),b=read('08-rpc-end'),r=delta(a,b);
assert.deepEqual(r,{cell:0,hardware:423540,total:423540});
const change=(v,qdma)=>({...v,qdma:{...v.qdma,...qdma}});
assert.equal(delta(a,change(b,{hw_ip_bytes:1})).total,r.total);
assert.equal(delta(a,change(b,{meter_epoch:42})).total,null);
assert.equal(delta(a,change(b,{mdma2_bytes:0})).total,null);
assert.equal(delta(a,{...b,dev:'ccmni3'}).total,null);
assert.equal(delta(a,{...b,t:a.t+16}).total,null);
assert.equal(delta(a,{...b,qdma:null}).total,null);
assert.equal(delta(a,{...b,cell_tx_bytes:b.cell_tx_bytes+700}).total,424240);
assert.equal(delta({...a,dev:'ccmni3'},change({...b,dev:'ccmni3'},{mdma3_bytes:14500})).total,14500);
assert.equal(delta({...a,qdma:null},{...b,qdma:null,cell_tx_bytes:b.cell_tx_bytes+125}).total,125);
assert.equal(delta(null,b).total,null);
assert(!/fault_dtx|fault_drx|"src"|"dst"/.test(JSON.stringify(b.qdma)));
let tick, input, cards={};
function E(tag,attr,children){return {tag,children,replaceChildren(...items){this.children=items}}}
const q={note:E,tools:E,btn:E,page:E,panel(title,items){cards[title]=items}};
const screen=new Function('view','rpc','q','poll','L','E',code)(
 {extend:x=>x},{declare:()=>async()=>input},q,{add:f=>{tick=f}}, {url:x=>x}, E);
screen.render();
(async()=>{
 // Lab69 supplied the live /proc. Exercise Lab70-only view sections too.
 for(const sample of [a,b]){input={...sample,lab:70,ppe:true};await tick()}
 const rows=Object.fromEntries(cards['实时计数'][0].children.map(row=>row.children.map(cell=>cell.children[0])));
 const mbps=(r.total*8/1e6/(b.t-a.t)).toFixed(2);
 assert.equal(rows['上行拆分 · 接口 / 硬件 Mbps'],'0.00 / '+mbps);
 assert(rows['下行 / 上行  Mbps'].endsWith(' / '+mbps));
 console.log(JSON.stringify({elapsed:(b.t-a.t).toFixed(2),...r,mbps,rows:Object.keys(rows).length,upload:rows['上行候选 / 达标 / 入选']}));
})().catch(e=>{console.error(e);process.exitCode=1});
