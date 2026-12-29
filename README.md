# 在仁宝 CAT Q10 上运行 OpenWrt

仁宝 CAT Q10（MediaTek MT6890）的 Linux 6.12 和 OpenWrt 移植。当前实验版本为 **P20 Lab86**，基于 Linux 6.12.118。GitHub Actions 和本地都通过 [port/lab86/kernel.sh](port/lab86/kernel.sh) 构建内核和驱动。

[查看构建](https://github.com/mazemingw/COMPAL-Q10-MT6890-OPENWRT612/actions/workflows/build.yml) · [本地编译](docs/BUILD.md) · [Lab86 源码](port/lab86) · [使用与反馈](port/lab86/说明.txt)

## P20 Lab86

Lab86 针对冷启动时偶发的 SIM 卡未识别，补齐原厂 SIM1 插拔中断参数。遇到故障，请先打开 **5G模组 → 基带与USB → 蜂窝网络 → SIM 诊断**，导出当前读数和异常快照，再从 **状态 → 系统日志** 导出系统日志、内核日志。重启会清空这些记录，分享前请隐去个人信息。

诊断读取 GPIO83、VSIM1 使能与稳定标志、基带查询情况。读数只能辅助排查，仍需在出现过故障的设备上验证冷启动和插拔。代码见 [CCCI](port/lab86/q86-sim.inc)、[PMIC](port/lab86/vsim.inc) 和 [LuCI](port/lab86/sim86.js)。

## 获取内核和驱动

在 [Actions](https://github.com/mazemingw/COMPAL-Q10-MT6890-OPENWRT612/actions/workflows/build.yml) 选择对应提交，下载 `q10-p20-lab86-linux-6.12.118`。压缩包包含 ARM64 内核、普通版和 P16 直供电版设备树、树内和外部模块、配置及 SHA-256 清单。旧任务保留当时的版本，下载前请核对提交号。

**Actions 产物不能直接刷机。** 默认构建没有嵌入启动所需的 initramfs。完整刷机包还需要匹配的根文件系统、厂商运行文件和本地签名材料。从 Lab85 升级须使用配套的 Lab86 启动镜像与根文件系统，详见[升级说明](port/lab86/说明.txt)。

## Lab46 至 Lab86 变更索引

| 版本 | 主要变化与入口 |
| --- | --- |
| Lab46–56 | [PPE 转发](docs/PPE-LAB46.md)、[IPv6 和 Wi-Fi](docs/LAB53-wifi.md)、[充电与 USB](port/lab56) |
| Lab57–63 | [实体按键](port/lab59)、[网页关机](port/lab60)、[QDMA 和 USB 诊断](port/lab63) |
| Lab64–73 | [多连接上行](port/lab67)、[常驻硬件上行](port/lab73)、[满载延迟测试](docs/LAB73-loaded-ping.md) |
| Lab74–82 | [PPE 与 CAKE](port/lab74)、[DPMAIF 内存优化](port/lab77)、[智能调速](docs/LAB82.md) |
| Lab83–86 | [选择性卸载](port/lab83)、[下行突发与 Wi-Fi 队列](port/lab84)、[LuCI 与内存日志](port/lab85)、[SIM 诊断](port/lab86) |

## P20 Lab45

[Lab45 源码与构建记录](port/lab45/README.md)包含 rpcd 异步回复修复、双向 CAKE 整形、泰尔测速曲线和 Nightfall 简体中文主题。供电管理使用自动电流策略。默认主题为 Design，默认转发为 FW4 软件卸载。软件低延迟和 PPE 硬件加速按需切换。

Lab45 已完成离线并发、故障注入、虚拟网卡队列及镜像校验。实际蜂窝负载延迟和 LuCI 长时间稳定性仍需上机验证。完整固件依赖本地构建树、厂商组件与签名材料。刷机前请阅读[配套说明](port/lab45/说明.txt)，备份配置与短信。

| 版本 | 源码和验证记录 |
| --- | --- |
| Lab37 至 Lab39 | [软件转发与短信](port/lab37/说明.txt) · [21700/50E](docs/LAB38.md) · [网页通话和电池曲线](docs/LAB39.md) |
| Lab40 至 Lab42P | [Lab40](port/lab40) · [Lab41](port/lab41) · [基带恢复与 TCP 建连](docs/LAB42.md) · [PPE 实测](docs/LAB42P-live.md) |
| Lab43 至 Lab45 | [尾包与统计](docs/LAB43.md) · [Lab43 实测](docs/LAB43-live.md) · [Lab44 概览](port/lab44/说明.txt) · [Lab45](port/lab45) |

## P20 Lab36

[Lab36 源码](port/lab36)包含 LuCI 概览分卡加载、按需采样、流量统计缓冲调整和快充退档诊断。离线验证范围与上机注意事项见[测试说明](port/lab36/说明.txt)。本次归档包含早期实验和 Lab26 至 Lab36 的源码，保留各版本原有的本地构建路径。

Lab36 的内核和根文件系统脚本依赖本地 Lab28 构建树、历史固件、测速组件和签名材料。仅克隆仓库无法生成完整可刷镜像。仓库不收录原机备份、构建缓存及签名私钥。

历史版本保留各自的构建脚本与验证记录。旧版独立构建入口为 [ci/lab25/build.sh](ci/lab25/build.sh)，对应产物和 Lab86 请勿混用。[Q10Pack 归档记录](docs/Q10PACK.md)仅涵盖至 Lab36 的历史版本。

## Lab25 改了什么

Lab24 上有人遇到插入 RTL8156 后概览停在加载页，重启后 CPU 调频也一直处于暂停状态。Lab25 把 USB 主控的初始化提前到开机阶段，给概览的供电和 USB 查询加了超时，并区分正常关机、调频校验中断和跑分失败。

Lab25 已完成独立编译。网卡长时间带载、主从反复切换、无电池冷启动和 PPE 硬件转发，还需要在真机上分别确认。[测试记录与复测方法](docs/LAB25.md)里写了该看哪些数据。

## 从哪里读代码

| 想了解的内容 | 入口 |
| --- | --- |
| 内核补丁、配置和设备树 | [内核改动](ci/linux.patch) · [新增驱动](ci/linux) · [Lab86 配置与内核增量](ci/lab86) · [DTS](ci/lab86/q10.dts) |
| 充电、OTG 和 USB 角色切换 | [Lab86 使用的供电驱动](port/lab56/q10_power.c) · [USB 切换服务](port/lab36/q10-role) · [USB 3 问题定位](USB3-ROOT-CAUSE.md) |
| CPU 调频和跑分 | [调频驱动](port/lab18/q10_dvfs.c) · [启动校验](port/lab25/q10-dvfs) · [CoreMark](port/lab25/q10-bench) |
| 基带、PPE 和 Wi-Fi | [CCCI](ci/linux/drivers/misc/mediatek) · [PPE](ci/linux/drivers/net/q10ppe) · [NXP](ci/nxp-mwifiex) |
| LuCI 页面和后台服务 | [Lab85 界面](port/lab85) · [Lab86 更新](port/lab86/patch.py) · [采样脚本](port/lab36/q10-summary) · [Lab25 文件映射](ci/lab25/overlay.json) |
| NAND 和 Windows 打包 | [44 分区布局](layouts/compal-cat-q10-nand-v1.json) · [Q10Pack](tools/Q10Pack) |

## 如果准备上机

先核对机器和分区表。这个分支针对已经重排的 44 分区布局，`rootfs_a` 是 `mtd43`。原厂 46 分区设备不能照搬这里的地址。请单独保管自己的完整备份，切勿混用其他机器的身份、校准或分区数据。

[早期移植记录](HISTORY.md)和[开发备忘](DEVELOPMENT-BACKLOG.md)保留了当时的试验过程。旧记录里的路径、版本号和刷写方法只适用于对应阶段。
