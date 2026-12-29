from pathlib import Path
import sys


root = Path(sys.argv[1])
for path, old, new, matches in (
    ('usr/libexec/rpcd/q10', 'system_lab Lab64', 'system_lab Lab65', 1),
    ('www/luci-static/resources/view/q10/about.js', 'P20-Lab64', 'P20-Lab65', 1),
    ('usr/sbin/q10-ports', 'json_add_string system_lab Lab64', 'json_add_string system_lab Lab65', 2),
):
    file = root / path
    text = file.read_text(encoding='utf-8')
    assert text.count(old) == matches, path
    file.write_text(text.replace(old, new), encoding='utf-8', newline='\n')
