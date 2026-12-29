  const readSIM=rpc.declare({object:'q10',method:'sim_diag',expect:{},nobatch:true});
  const simText=E('div',{style:'white-space:pre-line;overflow-wrap:anywhere',role:'status'});
  let reportSIM;
  function simLine(label,s){
   const bit=(x,one,zero)=>x===1?one:x===0?zero:'未知';
   const queried=s.eint_query_mask>0?'基带已查询':s.eint_query_mask===0?'暂未见查询':'查询未知';
   const time=s.uptime_s>=0?'（开机 '+s.uptime_s+' 秒）':'';
   return label+time+' · GPIO83 '+bit(s.gpio83,'高','低')+' · VSIM1 '+bit(s.vsim1_en,'使能','关闭')+
    ' / 稳定标志 '+bit(s.vsim1_stb,'有','无')+' · 插拔配置 '+bit(s.eint_loaded,'已加载','未加载')+' / '+queried;
  }
  const exportSIM=q.btn('导出 SIM 诊断',()=>{
   if(!reportSIM)return;
   const url=URL.createObjectURL(new Blob([JSON.stringify(reportSIM,null,2)],{type:'application/json'}));
   const link=document.createElement('a');
   link.href=url;link.download='Q10-SIM-Lab86-'+Date.now()+'.json';
   document.body.appendChild(link);link.click();link.remove();
   setTimeout(()=>URL.revokeObjectURL(url),1000);
  });
  function showExport(visible){
   exportSIM.disabled=!visible;
   exportSIM.style.setProperty('display',visible?'inline-flex':'none','important');
  }
  showExport(false);
  const checkSIM=q.btn('SIM 诊断',async()=>{
   if(checkSIM.disabled)return;
   checkSIM.disabled=true;showExport(false);reportSIM=null;
   simText.textContent='读取中…';
   try{
    const data=await readSIM();
    if(!data||data.format!=='q10-sim-86'||!data.current)throw Error();
    const lines=[simLine('当前',data.current)];
    if(data.pending)lines.push(simLine('最近等待识别',data.pending));
    if(data.absent)lines.push(simLine('最近未识别到卡',data.absent));
    lines.push('引脚电平和供电标志仅供排查。请在重启前导出。');
    simText.textContent=lines.join('\n');
    reportSIM=data;showExport(true);
   }catch(e){simText.textContent='读取失败，请稍后重试。';}
   finally{checkSIM.disabled=false;}
  });
