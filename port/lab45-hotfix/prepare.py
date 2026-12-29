"""Prepare a test build next to the immutable Lab45 release."""
from pathlib import Path
import shutil
import subprocess
import sys

here = Path(__file__).resolve().parent
release = here.parent / 'lab45'
out = here.parents[1] / 'out/lab45'
work = out / 'taier-fix'
subprocess.run([sys.executable, release / 'prepare.py'], check=True)
work.mkdir(exist_ok=True)
for name in ('go.mod','meter.go','meter_test.go','protocol.go','measure.go',
             'sockopt_linux.go','sockopt_other.go','netbind.go','subset.go'):
    shutil.copyfile(out / 'taier' / name, work / name)

def edit(filename, changes):
    s = filename.read_text(encoding='utf8')
    for a, b in changes:
        assert s.count(a) == 1, a
        s = s.replace(a, b)
    filename.write_bytes(s.encode('utf8'))

# Keep the original service order, HTTPS preference and retry count. Enforce
# a per-endpoint deadline. Reject HTML error pages before selecting a host.
edit(work / 'protocol.go', [
    ('"net/http"', '"net/http"\n\t"net/netip"'),
    ('getIpLocSP.php", 6*time.Second)', 'getIpLocSP.php", 1800*time.Millisecond)'),
    ('info.IP = parts[0]', '''ip, parseErr := netip.ParseAddr(strings.TrimSpace(parts[0]))
        if parseErr != nil || ip.Zone() != "" || !ip.IsGlobalUnicast() {
            continue
        }
        info.IP = ip.Unmap().String()'''),
    ('v.Encode(), 10*time.Second)', 'v.Encode(), 3500*time.Millisecond)'),
])
shutil.copyfile(here / 'locate_test.go', work / 'locate_test.go')
shutil.copyfile(release / 'taier.js', work / 'taier.js')
edit(work / 'taier.js', [
    ('未能识别网络，请检查网络连接。', '泰尔入口未返回有效的出口 IP。请稍后重试，或打开其他网站检查网络。'),
    ("locate:'识别网络'", "locate:'正在向泰尔查询出口 IP'"),
    ("select:'选择节点'", "select:'正在匹配并探测节点'"),
    ("queue:'连接节点'", "queue:'正在等待测速节点'"),
])
