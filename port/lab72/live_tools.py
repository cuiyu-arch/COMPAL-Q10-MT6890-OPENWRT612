"""Rebuild Lab72 userspace hotfix files without changing the signed base."""
from pathlib import Path
import hashlib
import sys
src=Path(__file__).resolve().parent
dst=Path(sys.argv[1])
dst.mkdir(exist_ok=True,parents=True)
sh=(src/'q10-qdma-flow').read_text()
assert sh.count('flock -n 9 || exit 1')==1
sh=sh.replace('flock -n 9 || exit 1','''# Watch ticks can be skipped. Let an explicit stop wait for a tick that
# already owns the lock, rather than silently leaving a resident lease up.
if [ "\x24{1:-status}" = watch ]; then
    flock -n 9 || exit 0
else
    flock -w 2 9 || { echo 'QDMA control is busy' >&2;exit 1; }
fi''').replace("*'reason=busy-before-retire '*)", "*'reason=busy-before-retire '*|*'reason=cache-after-ka '*)")
(dst/'q10-qdma-flow').write_bytes(sh.encode())
b=Path(sys.argv[2]).read_bytes()
assert hashlib.sha256(b).hexdigest()=='4e18ff1f697d2c59cb5e28785afed31ba37b0cb7f83e27a983f9c733d7f7825e'
assert b'cache_syncs cache_fail' in b
(dst/'q10-ppe.lua').write_bytes(b.replace(b'cache_syncs cache_fail',b'cache_syncs cache_fail cache_waits cache_post cache_injected cache_rechecks'))
(dst/'watch_test.py').write_bytes((src/'watch_test.py').read_bytes())
