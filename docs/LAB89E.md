# Lab89E 内核早期直供测试版

[使用说明和 TTL 关键字](../port/lab89e/说明.txt) · [校验结果](../out/lab89e/verify.log) · [三套本机增量目录](../out/lab89e/updates.log)

## 供电判断

本次没有故障机 TTL 或电源波形。开机后复位符合欠压表现，无法据此排除看门狗、内核异常等原因。已有其他设备日志在启动约 0.64 秒进入 RT9467 驱动，该时间仅用于判断先后顺序。若故障机在首次访问 I²C 前已复位，Linux 驱动无法解决。

普通版通过 [input.py](../port/lab89e/input.py) 去掉以 TS 开路推断无电池的代码和 L89D 的单向停充逻辑。保持原有电芯保护、硬件温控和有效温度下的协商。缺温度信息时无法据此确认电池状态，普通版不申请高压或反向供电。芯片是否接受充电仍取决于板上条件。

两个直供设备树使用同一段 [probe 逻辑](../port/lab89e/direct-sink.inc)。[接入位置](../port/lab89e/direct.py) 在读取充电器 ID、关闭充电和取得 ID 检测器后，早于注册 power_supply。P16 执行 cell_guard，Lab37 不设置恒压、充电电流或补偿。两个版本都要求充电关闭、功率转换开启、没有充电电流或故障，芯片结温在允许范围内。不读取电芯温度来决定是否申请输入供电。

仅允许 Type-C 受电、ID 非主机和 BC1.2 明确识别的 DCP。协商使用原 Q10 vendor DPDM 写法，不发 PE 充电脉冲。RT9467 [手册第 22 页](https://www.richtek.com/assets/product_file/RT9467/RT9467_DS-02.pdf#page=22)区分系统供电和电池充电，[第 43 页](https://www.richtek.com/assets/product_file/RT9467/RT9467_DS-02.pdf#page=43)将 0x13 的高三位标为保留，无法用公开手册担保该写法对特定芯片与适配器有效。仅以读回及实际 VBUS 双采样确认成功。

内核同步阶段有有限轮次和超时。工作队列随后监视输入并在失败时撤销请求。启用 USB 数据角色前再次检查 5 V 范围。启动阶段早于 UCI，无法预知保存的 USB 模式。不要把 USB 开关视为直供版上电时的禁升压开关。默认自动模式可维持已验证的 9 V，强制数据模式生效后释放请求。S16 和 S99 不再运行直供协商脚本。

## 构建及复核

1. 使用原 L89 构建环境和 Q10_INIT_FILES，运行 bash port/lab89e/kernel.sh、bash port/lab89e/stage.sh。本次先完整编译基线，再增量编译驱动和 initramfs，核对 Module.symvers、内核配置、DTB 和放置测试。内核 ABI 为 6.12.118-q10-openwrt-nvmex-P20-Lab89E。
2. Windows 运行 port/lab89e/image.ps1，传入生成的 ARM64 校验器。Linux 运行 bash port/lab89e/build.sh，保留 [release.log](../out/lab89e/release.log)。使用 L89 和 L89D 历史镜像验证跨版拒绝。根镜像回读 2809 项，网络控制器和调速程序与 L89 相同。
3. 对实际编译树运行 test-direct.py、test-power.py 和 test-early.py，最后一项另传根目录。结合 lab73-compat/test-role.py、lab88/test_handoff.py 和 lab89/test_isolation.py 输出 [guards.log](../out/lab89e/guards.log)。模拟测试覆盖了两版各 256 种 CTRL2 初值、8 种识别码、27 种准入异常、11 种运行故障、普通版 407 种 TS 输入和 USB 角色判断。对最终镜像解出的视图运行 test-ui.cjs 和 lab89/view_test.js。
4. 设置 Q10_NET_OUT 指向 out/lab89e，运行 bash port/lab89/repeat-net.sh。两种负载各三轮，见 [网络记录](../out/lab89e/net-runs.log)。虚拟机没有实际 Q10 电源、5 GHz 射频或蜂窝链路。
5. 使用 port/lab89e/pack.py 校验三套签名启动镜像及共用根镜像，固定摘要后加 --verify-only。tools/Q10Pack/build.ps1 使用 -P20Lab89 -Early9V，另加 -Test 构建检查程序。运行 port/lab89e 下的 check-wpf.ps1、generate-update.ps1 -CheckOnly 和 check-pack.ps1，日志分别为 wpf.log、embedded.log、updates.log。最后执行 python port/lab89e/verify.py。

本次只生成增量目录。44 分区定义不变，仅选中 boot_a、boot_b、rootfs_a。未读用户设备备份，未生成含设备身份的全量包，未刷机。
