from pathlib import Path
import sys


root = Path(sys.argv[1])


def edit(path, old, new):
    file = root / path
    text = file.read_text(encoding='utf-8')
    assert text.count(old) == 1, (path, old)
    file.write_text(text.replace(old, new), encoding='utf-8', newline='\n')


rpc = 'usr/libexec/rpcd/q10-uplink-probe'
edit(rpc, 'snapshot() {', '''gmac_ingress() {
    for dev in /sys/class/net/*; do
        driver=$(readlink "$dev/device/driver" 2>/dev/null) || continue
        if [ "${driver##*/}" = mtk_soc_eth ]; then
            printf 'sdk_gmac_netdev %s\\n' "${dev##*/}"
            return
        fi
    done
    echo 'sdk_gmac_netdev absent'
}

snapshot() {''')
edit(rpc, 'before=$(snapshot)', 'before=$(snapshot)\ningress=$(gmac_ingress)')
edit(rpc, "printf '%s\\n%s\\n' 'state running' \"$before\"",
     "printf '%s\\n%s\\n%s\\n' 'state running' \"$ingress\" \"$before\"")
edit(rpc, "        echo 'delta'", "        printf '%s\\n' \"$ingress\"\n        echo 'delta'")

edit('usr/libexec/rpcd/q10', 'system_lab Lab61', 'system_lab Lab62')
edit('www/luci-static/resources/view/q10/about.js', 'P20-Lab61', 'P20-Lab62')
edit('www/luci-static/resources/view/q10/ppe.js',
     '仅记录软件发送路径上的候选和匹配。开启后用客户端上传 TCP 流量。',
     '上行探测记录软件发送时的候选、匹配及原厂 GMAC 入口状态。开启后用客户端上传 TCP 流量。')
