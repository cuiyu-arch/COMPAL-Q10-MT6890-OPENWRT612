from pathlib import Path
import sys


root = Path(sys.argv[1])


def edit(path, changes):
    file = root / path
    data = file.read_text(encoding='utf-8')
    for old, new, count in changes:
        assert data.count(old) == count, (path, old)
        data = data.replace(old, new)
    file.write_text(data, encoding='utf-8', newline='\n')


edit('usr/libexec/rpcd/q10', [('system_lab Lab62', 'system_lab Lab63', 1)])
edit('www/luci-static/resources/view/q10/about.js', [('P20-Lab62', 'P20-Lab63', 1)])
edit('www/luci-static/resources/view/q10/overview.js', [
    ("'Q10-USB-Lab56-'+Date.now()", "'Q10-USB-'+(r.system_lab||'Lab63')+'-'+Date.now()", 1),
    ("'host-failed':'USB 主机切换失败'", "'role-mismatch':'Type-C 未协商为主机','host-failed':'USB 主机切换失败'", 1),
])
edit('usr/sbin/q10-ports', [
    ('json_add_string system_lab Lab56', 'json_add_string system_lab Lab63', 2),
    (''' json_add_string usb_events "$(dmesg | grep -E 'Lab56 (xHCI|OTG|.*role-start|.*role-ack)|xhci-mtk .*failed' | tail -28)"''',
     ''' json_add_string usb_events "$(dmesg | grep -Ei 'q10-sgm7220|q10-power .* OTG|mtu3 |xhci[-_]mtk|usb [0-9]+-[0-9.]+:|usbcore:.*(r8152|asix|cdc_|ax88179|lan78xx)|r815[236]|over.current|cannot enable.*port|unable to enumerate' | tail -100)"
 json_add_string usb_detail "$(/usr/libexec/q10-usb-detail)"''', 1),
])
