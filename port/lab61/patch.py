from pathlib import Path
import sys

r = Path(sys.argv[1])


def edit(path, old, new):
    f = r / path
    s = f.read_text()
    assert s.count(old) == 1, (path, old)
    f.write_text(s.replace(old, new), newline='\n')


sysauth = 'usr/share/ucode/luci/template/themes/nightfall/sysauth.ut'
marker = '\n\t\t/* последний замер скорости:'
edit(sysauth, marker, '''
		/* Read local cellular state without the Nightfall monitor. */
		try {
			const cell = ubus.call('network.interface.cellular', 'status');
			const cell6 = ubus.call('network.interface.cellular6', 'status');
			nfms = '';
			nfnet = (cell?.up || cell6?.up) ? 'up' :
				(cell?.pending || cell6?.pending) ? 'pending' :
				(cell != null || cell6 != null) ? 'down' : 'none';
		}
		catch (e) {
			nfms = '';
			nfnet = 'none';
		}
''' + marker)
edit('usr/share/ucode/luci/template/themes/nightfall/header.ut',
     '/nightfall.js?v=20261216ae', '/nightfall.js?v=20261226-q10-cell')
theme = 'www/luci-static/nightfall/nightfall.js'
f = r / theme
s = f.read_text()
start, end = s.index('\tvar LTXT = {'), s.index('\tfunction loginCell')
labels = s[start:end]
for old, new in [
    ("net: 'Интернет'", "net: 'Мобильная сеть'"),
    ("net: 'Internet'", "net: 'Cellular'"),
    ("net: '互联网'", "net: '蜂窝网络'"),
    ("offline: 'нет связи', nodata", "offline: 'нет связи', connecting: 'подключение', nodata"),
    ("offline: 'offline', nodata", "offline: 'offline', connecting: 'connecting', nodata"),
    ("offline: '无连接', nodata", "offline: '未连接', connecting: '连接中', nodata"),
]:
    assert labels.count(old) == 1
    labels = labels.replace(old, new)
f.write_text(s[:start] + labels + s[end:], newline='\n')
edit(theme, "d.net === 'down' ? T.offline : T.nodata",
     "d.net === 'down' ? T.offline : d.net === 'pending' ? T.connecting : T.nodata")

ppe = 'www/luci-static/resources/view/q10/ppe.js'
edit(ppe, "const get=rpc.declare({object:'q10',method:'ppe_sample',expect:{}});", """
const get=rpc.declare({object:'q10',method:'ppe_sample',expect:{}});
const startUplink=rpc.declare({object:'q10-uplink-probe',method:'start',expect:{}});
const readUplink=rpc.declare({object:'q10-uplink-probe',method:'result',expect:{}});
""".strip())
edit(ppe, "  let records=[],prev=null,quiet=0;", r"""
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
""".rstrip())
edit(ppe, "{format:'q10-ppe-56',samples:records}", "{format:'q10-ppe-56',samples:records,uplink_probe:uplinkReport}")
edit(ppe, "    body.replaceChildren(...rows.map(a=>line(...a)));",
     "    if(watchingUplink)await refreshUplink();\n    body.replaceChildren(...rows.map(a=>line(...a)));")
edit(ppe, "   q.panel('实时计数',[body]),", """
   q.panel('上行探测',[
    q.note('仅记录软件发送路径上的候选和匹配。开启后用客户端上传 TCP 流量。'),
    probeStatus, q.tools([startProbe,loadProbe]), probeResult
   ]),
   q.panel('实时计数',[body]),
""".rstrip())
edit('www/luci-static/resources/view/q10/about.js', 'P20-Lab60', 'P20-Lab61')
edit('www/luci-static/resources/view/q10/about.js', '系统菜单新增关机。', '登录页显示蜂窝状态，PPE 诊断新增限时上行探测。系统菜单新增关机。')
edit('usr/libexec/rpcd/q10', 'system_lab Lab60', 'system_lab Lab61')
