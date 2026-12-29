"""Replay Lab49 teardown in a temporary tree. Run with Python 3 and GCC or MSVC."""
import os
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
root = here.parents[1]
source = Path('port/lab49/ppe/tail.inc')
test = (root / 'port/lab49/test-tail.py').read_text(encoding='utf8')
original = (root / source).read_text(encoding='utf8')
prefix = test.split("tests=r'''", 1)[1].split("''' + (s/'tail.inc')", 1)[0]
case = (here / 'case.c').read_text(encoding='utf8')


def check(work, name, body):
    f = work / (name + '.c')
    f.write_bytes(body.encode())
    exe = work / (name + ('.exe' if os.name == 'nt' else ''))
    if os.name == 'nt':
        args = ['cl.exe', '/nologo', '/std:c11', '/O2', '/TC', f, '/Fe:' + str(exe)]
    else:
        args = ['cc', '-std=c11', '-O2', '-Wall', f, '-o', exe]
    subprocess.run(args, cwd=work, check=True)
    subprocess.run([exe], cwd=work, check=True)


with tempfile.TemporaryDirectory() as td:
    work = Path(td)
    local = work / source
    local.parent.mkdir(parents=True)
    local.write_bytes(original.encode())
    # Reuse the original suite's driver fragments and userspace stubs.
    ns = {}
    os.chdir(root)
    exec(test.split('with tempfile.TemporaryDirectory()', 1)[0], ns)
    assert ns['tests'].count(original) == 1
    for patched, name in enumerate(('stock', 'candidate')):
        if patched:
            subprocess.run(['git', 'apply', here / 'candidate.patch'], cwd=work, check=True)
        code = local.read_text(encoding='utf8')
        assert (code != original) == bool(patched)
        check(work, name, f'#define PATCHED {patched}\n' + prefix + code + '\n' + case)
        check(work, name + '-legacy', ns['tests'].replace(original, code))
        print(name, 'teardown and original tail tests passed', flush=True)
