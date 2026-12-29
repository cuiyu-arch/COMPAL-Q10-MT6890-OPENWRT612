"""Lab85 userspace on the verified Lab84 kernel and module ABI."""
from pathlib import Path
import sys, re, shutil

src = Path(__file__).resolve().parent
root = Path(sys.argv[1]).resolve()
web = root/'www/luci-static/resources'
view = web/'view/q10'
status = web/'view/status/include'
daemon = root/'usr/libexec'
tpl = root/'usr/share/ucode/luci/template'

def read(p):
    return p.read_bytes().decode('utf8')

def write(p, data):
    p.write_bytes(data.encode('utf8'))

def change(p, *edits):
    text = read(p)
    for a, b in edits:
        assert text.count(a) == 1, (p, a)
        text = text.replace(a, b)
    write(p, text)

def block(p, start, end, replacement=''):
    text = read(p)
    a = text.index(start)
    b = text.index(end, a)
    change(p, (text[a:b], replacement))

# System and kernel revisions are independent in the build RPC.
change(daemon/'rpcd/q10', ('system_lab Lab84', 'system_lab Lab85'))
ports = root/'usr/sbin/q10-ports'
assert read(ports).count('system_lab Lab84') == 2
write(ports, read(ports).replace('system_lab Lab84','system_lab Lab85'))
change(status/'10_system.js',
       ("'CPU 实测频率'", "'CPU 频率'"),
       ("_('Firmware Version'),(L.isObject(boardinfo.release)?",
        "_('Firmware Version'),(build.system_lab?build.system_lab+' · ':'')+(L.isObject(boardinfo.release)?"))
block(status/'29_ports.js', '  if(r.wifi5)', '  if(r.sw!=null)')
change(status/'29_ports.js', ('无线功率与连接数','连接数'))
# Only remove polling for the overview. Preserve the full USB diagnostics.
change(ports,
       ('Cache costly wireless capabilities and connection counts separately.', 'Cache connection counts separately.'),
       ('read -r sw hw; IFS= read -r five; IFS= read -r two;', 'read -r sw hw;'),
       ('  five=$(q10-txpower uap0 status)\n  two=$(q10-txpower muap0 status)\n', ''),
       (r'''printf '%s\n%s %s\n%s\n%s\n' "$ts" "$sw" "$hw" "$five" "$two"''',
        r'''printf '%s\n%s %s\n' "$ts" "$sw" "$hw"'''),
       (' json_add_string wifi5 "$five"\n json_add_string wifi2 "$two"\n', ''))
change(web/'q10-phone-header.js',
       ("'IMS 语音'", "'语音'"),
       ("rat.textContent=s.technology||'—';",
        "rat.textContent=/^NR(?: (?:SA|NSA))?$/.test(s.technology)?'5G':(s.technology||'—');"))
block(view/'overview.js', "    q.note('普通版自动模式下", ',notice,usbInfo,',
      "    q.note('更改模式需要重启一次，支持 RTL8150/8152/8153/8156、ASIX、LAN78xx、SMSC、SR9700/9800、AQC111 系列网卡。')")
change(view/'about.js', ('P20-Lab84','P20-Lab85'),
       ('无线设置支持发射功率请求，端口状态显示驱动回读和当前信道上限。',''))
block(view/'about.js', "  q.panel('本版更新'", "  q.panel('Lab11 更新'",
      "  q.panel('本版更新',[E('div',{},'精简概览、状态栏、USB-C 和流量加速页面。日志仅保存在内存中，请在重启前导出。沿用 Lab84 内核。')]),\n")
flow = view/'flow.js'
change(flow,
       ('未检测到 Lab84 驱动', '未检测到 PPE 驱动'),
       ('智能低延迟 · 等待调速器数据', '智能硬件流量卸载 · 等待调速器数据'),
       ('Q10 PPE 硬件加速（自动回退软件）','极速硬件流量卸载'),
       ('PPE 智能低延迟（实验）','智能硬件流量卸载'),
       ('智能模式按流量卸载，优先处理 ACK 和交互小包，自动调节带宽。',
        '智能模式自动调节带宽，减少下载对游戏和远程桌面的影响。'),
       ("E('h3',{},['运行状态']),summary,smart,limits,stats,detail,",
        """E('h3',{},['运行状态']),summary,smart,
   E('details',{style:'margin:12px 0'},[
    E('summary',{style:'cursor:pointer'},['详细统计']),limits,stats,detail,"""),
       ("旧连接仍可能走硬件。']),", "旧连接仍可能走硬件。'])]),"))
block(flow,"持续上传的 IPv4 TCP 443 连接", "');\n  uplink.depends",
      '加速符合条件的上传连接，异常时自动回退软件。')
block(view/'ppe.js', "     ['临时诊断落盘'", '\n')
# Load on authenticated management pages in every installed LuCI theme.
change(tpl/'footer.ut', ('{% include(\x60themes/\x24{theme}/footer\x60) %}', '''{% if (ctx.authsession && !blank_page && !rollback && !trigger_apply && !trigger_revert): %}
<script>L.require('q10-feedback').catch(function(e){ console.warn('Q10 feedback', e); });</script>
{% endif %}
{% include(\x60themes/\x24{theme}/footer\x60) %}'''))
shutil.copyfile(src/'q10-feedback.js', web/'q10-feedback.js')

# No periodic flash snapshots. Keep live counters, recovery logic and RAM traces.
diag = root/'usr/sbin/q10-diag'
shutil.copyfile(src/'q10-diag', diag)
diag.chmod(0o755)
watch = daemon/'q10-wifi-watch'
block(watch, 'persist() {', 'umask 077')
change(watch, (' persist wifi\n',''), (' checkpoint\n',''),
       ('rows=100; previous=0; refresh=0; hard_next=0; load_next=0; last_unplug=0; usb_next=0','rows=100'))
change(daemon/'q10-cell-watch', (' /usr/sbin/q10-diag cell >/dev/null 2>&1 || :\n',''))
change(daemon/'rpcd/q10-uplink-probe', ('    /usr/sbin/q10-diag ppe >/dev/null 2>&1\n',''))
change(root/'usr/lib/q10/q10-ppe.lua', ("fields('/tmp/q10-wifi56/flash','flash_active flash_remaining')\n",''))
change(daemon/'q10-md-recover',
       ('! cp "$D/md-last" "$guard.new"', '! (umask 077; : >"$guard.new")'),
       ('mv -f "$guard" /etc/q10/md-last-failure && note rearmed','rm -f "$guard" && note rearmed'))
# Retained UCI settings must not silently re-enable logging to a local file.
log = root/'etc/init.d/log'
block(log, 'start_service_file()', 'start_service_remote()')
block(log, 'register_mount_trigger()', 'service_triggers()')
change(log, ("\t\t'log_file:string' \\\n",''),
       ('\tconfig_foreach validate_log_section system register_mount_trigger\n',''),
       ('\tconfig_foreach validate_log_section system start_service_file\n',''))
change(web/'view/system/system.js',
       ("o=s.taboption('logging',form.Value,'log_file',_('Write system log to file'));o.optional=true;o.placeholder='/tmp/system.log';",''))
assert not (root/'etc/q10/lab56-diag').exists()
print('PASS Lab85 views, feedback notice and RAM-only diagnostics')
