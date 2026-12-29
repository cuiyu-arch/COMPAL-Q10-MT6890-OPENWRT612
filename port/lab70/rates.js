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
