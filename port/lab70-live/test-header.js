const fs=require('fs'),assert=require('assert').strict,path=require('path');
const load=name=>fs.readFileSync(path.join(process.argv[2],name),'utf8');
const code=load('after/q10-phone-header.js');
new Function(code);
const samples=load('01-luci.jsonl').trim().split('\n').map(line=>JSON.parse(line));
const read=b=>({dev:b.dev,t:b.t,tx:b.cell_tx_bytes,rx:b.cell_rx_bytes,
   meter_epoch:b.qdma.meter_epoch,mdma_bytes:b.qdma.mdma2_bytes});
const render=new Function('document','rx','tx','readTraffic',code.slice(code.indexOf(' let prev=null;'),code.indexOf(' target.parentNode.insertBefore'))+';return traffic;');
let cur,rx={},tx={};
const tick=render({hidden:false},rx,tx,async()=>cur);
function unit(x){
 const k=x>=1e9?3:x>=1e6?2:x>=1e3?1:0;
 const n=x/(1000**k);
 return n.toFixed(k&&n<100?1:0)+['B/s','KB/s','MB/s','GB/s'][k];
}
(async()=>{
 let old,hw=0,resets=0;
 for(const b of samples){
  cur=read(b);
  await tick();
  if(old){
   const dt=b.t-old.t,add=b.qdma.mdma2_bytes-old.qdma.mdma2_bytes;
   if(b.qdma.submitted<old.qdma.submitted)resets++;
   assert.equal(tx.textContent,'↑ '+unit((b.cell_tx_bytes-old.cell_tx_bytes+add)/dt));
   assert.equal(rx.textContent,'↓ '+unit((b.cell_rx_bytes-old.cell_rx_bytes)/dt));
   hw+=add;
  }else assert.equal(tx.textContent,'↑ —');
  old=b;
 }
 assert(hw>0&&resets>0);
 const next=async(obj,expected='—')=>{cur={...obj,t:cur.t+2};await tick();assert.equal(tx.textContent,'↑ '+expected)};
 await next({...cur,meter_epoch:123});
 await next({...cur,mdma_bytes:0});
 await next({...cur,meter_invalid:true});
 await next({dev:cur.dev,rx:cur.rx,tx:333});
 await next({...cur,tx:10333},'5.0KB/s');
 await next({...cur,dev:'ccmni3'});
 console.log({intervals:samples.length-1,hw,resets,transitionChecks:'OK'});
})().catch(e=>{console.error(e);process.exitCode=1});
