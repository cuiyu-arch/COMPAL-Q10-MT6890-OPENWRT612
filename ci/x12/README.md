# X12 内核与设备树构建（Linux 6.12.122）

这是 NEC X12（MediaTek MT6890）的 Linux 6.12.122 内核、设备树和驱动源码，取自已经调通内核/屏幕/按键/基带/Wi-Fi 的工作树，按 Linux 6.12.122 原始压缩包做成 `linux.patch` + `linux/` 增量文件，可由端口脚本重放。

- `ci/x12/linux.patch`：相对 Linux 6.12.122 的 30 个改动文件（DTS 目录 Makefile、MT6890 时钟、Pinmux、pinctrl-mt6880、PM domain、SPMI、MTU3、PCIe、mtk_eth、MT7530 开关、mtk-sd、mt7915 eeprom、hw_random、cpufreq 等）。
- `ci/x12/linux/`：新增源码，含 `drivers/misc/mediatek/` 下的 CCCI / ECCCI / CCMNI / MED 移植、`drivers/clk/mediatek/clk-mt6890.c`、`drivers/pinctrl/mediatek/pinctrl-mt6880.c`、`drivers/soc/mediatek/*mt6890*`、`drivers/thermal/mediatek/m2_*`、`arch/arm64/boot/dts/mediatek/mt6890-x12.*`、`include/dt-bindings/*` 等。
- `ci/x12/config`：编译 `.config`（`CONFIG_LOCALVERSION=""`、`CONFIG_INITRAMFS_SOURCE=""`，未嵌入 initramfs，模块签名启用）。
- `port/x12/kernel.sh`：从 kernel.org 下载并校验 `linux-6.12.122.tar.xz`，应用补丁、复制新增文件、`olddefconfig`，编译 `Image`、`modules` 和 `mt6890-x12.dtb`，然后调用 `port/x12/collect.sh` 收集校验。
- `.github/workflows/x12.yml`：在 `x12` 分支推送或手动触发时构建，上传 `x12-linux-6.12.122`。

产物未签名、未嵌入根文件系统，不能直接刷入设备；设备 NV、校准、签名私钥和 Q10 的私有根文件系统均不随仓库分发。

在仓库根执行 `JOBS=4 bash port/x12/kernel.sh` 即可复现（需要 clang-18 / lld-18 / llvm-18 等，见工作流依赖）。
