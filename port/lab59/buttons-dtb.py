"""Add the two CAT Q10 inputs without changing existing GPIO consumers."""
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts"))
from fdt import read_fdt

source, target = map(Path, sys.argv[1:])
original, _ = read_fdt(source.read_bytes())
gpio_path = "/pinctrl@10005000"
pmic_path = "/spmi@10026000/pmic@4"
buttons_path = "/q10-buttons"
gpio_handle, = struct.unpack(">I", original[gpio_path]["phandle"])
assert original[pmic_path]["compatible"] == b"compal,q10-mt6330-rf\0"
assert buttons_path not in original
assert "gpio-controller" in original[gpio_path]
assert original[gpio_path]["#gpio-cells"] == struct.pack(">I", 2)

for path, props in original.items():
    for name, value in props.items():
        if name == "gpios" or name.endswith("-gpios"):
            cells = struct.unpack(f">{len(value)//4}I", value)
            assert all(pair != (gpio_handle, 6) for pair in zip(cells, cells[1:])), (path, name)

pmic_phandle = original[pmic_path].get("phandle")
if pmic_phandle:
    pmic_handle, = struct.unpack(">I", pmic_phandle)
else:
    pmic_handle = 1 + max(struct.unpack(">I", ds[key])[0] for ds in original.values()
                          for key in ("phandle", "linux,phandle") if key in ds)

shutil.copyfile(source, target)

def fdtput(*args):
    subprocess.run(["fdtput", *args], check=True)

if pmic_phandle is None:
    fdtput("-t", "u", str(target), pmic_path, "phandle", str(pmic_handle))
fdtput("-c", str(target), buttons_path)
fdtput("-t", "s", str(target), buttons_path, "compatible", "compal,q10-buttons")
fdtput("-t", "u", str(target), buttons_path, "reset-gpios", str(gpio_handle), "6", "1")
fdtput("-t", "u", str(target), buttons_path, "power-pmic", str(pmic_handle))
nodes, _ = read_fdt(target.read_bytes())
assert nodes.pop(buttons_path) == {
    "compatible": b"compal,q10-buttons\0",
    "reset-gpios": struct.pack(">III", gpio_handle, 6, 1),
    "power-pmic": struct.pack(">I", pmic_handle),
}
if pmic_phandle is None:
    assert nodes[pmic_path].pop("phandle") == struct.pack(">I", pmic_handle)
assert nodes == original
