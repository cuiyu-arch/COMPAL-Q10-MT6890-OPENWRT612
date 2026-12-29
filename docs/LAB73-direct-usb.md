# Lab73 无电池启动与外部供电 USB 主机

[生成器选择与复测说明](../port/lab73-compat/说明.md)

## 回归范围

用户确认 Lab37 可启动和 Lab73 不可启动两次均选直供版。尚无故障串口记录、供电参数或扩展坞型号。比对的是 Lab37 归档源码、Lab73 构建机实际源码、签名启动镜像和生成器内置 UBI。未取得反馈用户手上的刷写文件。

- Lab37 和原 Lab73 都用设备树 `compal,q10-rt9467-p16legacy` 选择内置 P16 驱动。原 Lab73 的普通版与直供版共用内核和根文件系统，设备树只有充电器节点不同。普通版的 `bare_power()` 不在 P16 路径里。
- [Lab37 P16](../port/lab37/p16-power.c) 和 [Lab73 继承的 P16](../port/lab56/p16-power.c) 的电源差异集中在 Lab38 引入的 `cell_guard()`。Lab73 在探测和周期任务中核验 RT9467 恒压寄存器 0x04 和补偿寄存器 0x1a，保留已有较低目标。重复校验失败会尝试关闭 CHG_EN，探测期还会返回 -EIO。这能解释电源节点缺失，无法单独证明整机掉电。
- 两版 `p16-charge.c` 一致。Lab73 镜像中的 `q10-charge-p16`、`q10-wait-power`、`q10-autostart` 与 Lab37 对应源码逐字节相同。P16 报告 `presence=-1`，等待脚本通常约两秒报告 unknown，随后继续启动基带。它不保证电源能承受射频负载。Lab37 去除了 MED/PPE，Lab73 保留它们，启动负载和时序仍是候选因素。应先分清引导前复位、驱动探测失败、基带启动时掉电及单纯 USB 管理不可达。

## 实现和边界

普通版使用原 Lab73 两份镜像。两个直供版本共用同一份新内核、初始文件系统、内核模块、根文件系统和 USB 角色代码。只在充电器节点选择 `p16legacy` 或 `p16-lab37`，避免把旧内核和新模块混用。Lab37 路径保留 P16 遥测，不执行电芯校验，不进行 DCP 协商。标准直供保留现有电芯校验及原协商条件，同时禁止在主机模式下协商。

SGM7220 的 0x09 高两位报告连接状态。01 表示 Attached.SRC，10 表示 Attached.SNK。芯片上报的接线方向不能证明 VBUS 实际由谁供电。项目只读 CC，不改电流广告。USB PD 可以分别交换数据和供电角色，本机当前驱动没有实现这些交换。[SGM7220 手册](https://www.sg-micro.com/rect/assets/bec47c84-84b4-4015-8d61-9433e0d76583/SGM7220.pdf) [USB-IF Type-C 规范 §4.5.1.4](https://www.usb.org/sites/default/files/USB%20Type-C%20Spec%20R2.0%20-%20August%202019.pdf#page=159)

[直供驱动](../port/lab73-compat/p16-power.c) 使用 [角色判断](../port/lab73-compat/direct-role.h) 区分数据主机与电源输出。采样核对 0x50 的 PWR_RDY、温控状态和 0x01 的 OPA_MODE、HZ。主机候选在 ADC 前后重读 CC、ID 和电源状态，连续两轮通过后调用 MTU3，再核对实际角色和接线。异常时请求 NONE，切换失败后等待拔插。禁止调用普通版的升压路径。MTU3 在 role switch 模式跳过 VBUS regulator，板级设备树不提供 drvbus GPIO。硬件电源方向和隔离仍要实测。[RT9467 手册，寄存器 0x01、0x50 与 §15.5](https://www.richtek.com/assets/product_file/RT9467/RT9467_DS-02.pdf)

自动与常规主机要求 CC=1、id_host=1 和稳定外部 5 V。手动选择“主机 · 受电扩展坞”后，UCI 存储 `dock`，下一次启动写入 `data_mode=3`，只允许 CC=2、id_host=0。旧 `host` 配置不会自动授权。`sink_host=1` 仅标识能力，`host_status=sink-host` 且 `role=host` 表示本机已切换。选择 dock 后不配置 gadget，用户态和驱动均禁止快充请求。若读数不稳、接线不符或控制器回读失败则请求 NONE。旧内核不开放该选项。

受电状态不能区分电脑、充电器或扩展坞，界面保存前须确认专用接线。软件只能切换本机数据角色，无法完成对端 PD 交换或验证隔离。实际支持范围需要逐一验证。已有 RTL8152 系列、ASIX、LAN78xx、CDC 等驱动编入内核。保留原 `q10-role` 和 `q10-host-lan` 的接口白名单与网桥检查。

## 构建和核对

- Ubuntu 现有 Lab73 环境运行 `bash port/lab73-compat/kernel.sh`、`bash port/lab73-compat/root.sh`。使用独立目录 `out/lab73-compat`。内核配置、Module.symvers、普通版驱动目标文件和内嵌 initramfs 与 Lab73 一致。QEMU 只检查地址放置和早期用户空间。根镜像回读 2803 项，Lab73 签名校验通过，Lab72 拒绝。
- 运行 `python3 port/lab73-compat/test-role.py` 和 `python3 port/lab73-compat/test-boot.py`。前者编译实际角色判断和切换函数并模拟 I²C、MTU3，覆盖 832680 组输入及切换序列。后者用目标 ARM BusyBox 模拟启动、RPC、协商排除和 LAN 网卡筛选。界面用 `node port/lab73-compat/test-ui.cjs` 测试。
- Windows 将构建输出 Image、config、qemu-placement-test.json、root.log 和 Lab73-USB-LuCI.ubi 放入同名目录。运行 `python port/lab73-compat/pack.py` 打包签名并核对两份 DT 与 Image。产物哈希固定在同目录源码的三个 .sha256 文件中。重新构建的时间戳、UBI 序号及每次签名的随机盐均可能改变哈希。核对并单独更新固定值后，用 `python port/lab73-compat/pack.py --verify-only` 原地复验，避免重新签名。
- 使用 `./tools/Q10Pack/build.ps1 -P20Lab73 -Lab37Compat` 生成独立 EXE。原 `-P20Lab73` 构建入口保留。用 `./port/lab73-compat/check-pack.ps1` 实际生成三种增量包核对。加 `-Test` 构建测试程序后用 `-FullTest -Backup <本机备份路径>` 核对两个直供全量包。没有刷写或改动设备。

## Ubuntu 空间维护

本次移除 Lab51 至 Lab71 的旧回读副本和非最后一次构建的重复展开根目录，保留各版 last 指向的根、镜像和脚本。Lab51 至 Lab55、Lab68 至 Lab70 的内核工作树已逐份压缩并用 tar 比对。再次使用这些旧树前，按各自 `out/lab编号/restore-kernel.txt` 还原同目录 `kernel-work.tar.zst`。两轮共回收约 21.95 GiB。Lab56、Lab71 至 Lab73 和本次直供工作树保留展开状态。
