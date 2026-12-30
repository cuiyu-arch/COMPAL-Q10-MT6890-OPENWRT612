// Check the release system page and the actual CSV export code.
const assert=require('node:assert/strict'),fs=require('node:fs');
const view=process.argv[2]+'/www/luci-static/resources/view/';
const sys=fs.readFileSync(view+'status/include/10_system.js','utf8');
const make=(name,attrs,children=[])=>({name,children,appendChild(x){this.children.push(x)}});
const ctx={baseclass:{extend:x=>x},E:make,_:x=>x,L:{isObject:x=>!!x},rpc:{declare:()=>async()=>({})},uci:{get:()=>null}};
const page=Function(...Object.keys(ctx),sys)(...Object.values(ctx));
const description='OpenWrt 25.12.6 r33311-981c978eff',kernel='6.12.118-q10-openwrt-nvmex-P20-Lab90';
for(const system_lab of ['Lab89','Lab90',null]){
 const data=page.render([{kernel,release:{description}},{},{branch:'LuCI openwrt-25.12 branch',revision:'26.345.78775~a82301f'},0,null,{},{},{system_lab}]);
 const pairs=Object.fromEntries(data.children.map(x=>x.children.map(y=>y.children[0])));
 assert.equal(pairs['Firmware Version'],description+' / LuCI openwrt-25.12 branch 26.345.78775~a82301f');
 assert.equal(pairs['Kernel Version'],kernel);
}
console.log('PASS OpenWrt / LuCI version without lab prefix, full kernel ABI');
const power=fs.readFileSync(view+'q10/power.js','utf8');
const source=power.slice(power.indexOf(' const zeroRead='),power.indexOf(" return q.page('供电管理',[\n"));
const head='boot_id,unix_s,uptime_s,event,soc_50e,vbat_uv\n';
let contents,clicked=false;
const api={
 q:{note:textContent=>({textContent}),btn:(label,click)=>({click})},
 rpc:{declare:()=>async n=>{const file=contents[n<16?0:1];return {size:file.length,data:file.slice((n%16)*32768,(n%16+1)*32768)}}},
 document:{createElement:()=>({click(){clicked=true}})},URL:{createObjectURL(b){api.blob=b}},setTimeout:()=>{}
};
const ui=Function(...Object.keys(api),source+'\nreturn {zeroButton,zeroNote}')( ...Object.values(api));
(async()=>{
 contents=['',''];await ui.zeroButton.click();assert(!clicked);
 const a='A,10,5,zero,0,3300000\n'.repeat(1800),b='B,20,10,sample,1,3390000\n';
 contents=[head+a,head+b+'partial'];await ui.zeroButton.click();
 assert(clicked && !ui.zeroButton.disabled);
 assert.equal(await api.blob.text(),head+a+b);
 console.log('PASS CSV export empty state, paging, rotation, one header and partial tail');
})().catch(e=>{console.error(e);process.exitCode=1});
