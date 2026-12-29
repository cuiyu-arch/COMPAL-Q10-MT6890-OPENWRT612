# Q10 P20 Lab86 独立构建

这是用于开发和比对的 ARM64 Linux 6.12.118 内核、设备树和驱动。产物未签名。默认构建不嵌入 initramfs，不提供 OpenWrt 根文件系统和厂商运行固件。**请勿直接刷入设备或混用发布版模块。**

- 普通版使用 `mt6890-q10-lab86-p20.dtb`，无电池直供版使用 `mt6890-q10-lab86-p16.dtb`。两者均含原厂 SIM1 插拔参数。
- `modules.tar.gz` 收录内核树内模块。`external/` 包含外部驱动，NAND 驱动与本地 Lab86 一致，允许写入根分区和两个基带固件分区。构建和校验过程不会连接设备或写入分区。
- `q10-root` 为早期用户空间工具。独立构建不包含可供 LuCI 升级的 UBI 文件。
- 在产物目录执行 `sha256sum -c SHA256SUMS` 核对完整性。

仓库内执行 `JOBS=4 bash port/lab86/kernel.sh`，依赖和输出见仓库根目录的 `docs/BUILD.md`。
