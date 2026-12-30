# Lab90

基准为 [Lab89E-Direct37-Dock](LAB89E.md)。保留原始 port/lab89e、旧生成器及 [改动前工作树归档](../out/baselines/Lab89E-Direct37-Dock-source.zip)。归档校验值为 7cc323c2f5653336613ec2ca36cc12726275be6f287caa26054b58be959fa599。移除 Lab89E1 到 E8 测试分支，未引入临时无线禁用、延时或者特定坏块板的配置。Ubuntu [清理记录](../out/lab90/cleanup.log) 保留了路径和清理前后的空间读数。

## 交付与边界

[使用说明](../port/lab90/说明.txt) · [增量目录](../out/lab90/updates.log) · [校验和](../out/lab90/SHA256SUMS)

普通版保持原充电策略。移除不存在的可选 BQ27426 探测和 UI 电量覆盖。只有普通版设备树会启动 S16q10-zero。每 5 秒读取一次现有的内核遥测，只有有效 soc_50e 为 0 才开始写入。触发后按启动周期锁存，异常样本跳过，正常关机尽量补采。每条记录单独 fsync，文件是 /etc/q10/zero-voltage.csv 和 .1，单个上限 512 KiB。日志按时间轮换，超限会淘汰最旧数据。导出通过只读的 power_zero RPC 分页拉取。没有更改电量曲线或关机阈值。

两个直供版共享内核及根镜像，由 DT 区分。P16 保留原 cell_guard 保护，绕开 Lab37 主动识别和电压请求。P16 CPUFreq 最高档索引 5，启动校验使用 4、5、4。内核按 DT 限制 ceiling、调频表、温控恢复、最终请求。原固件启动频率由平台决定。普通版和 Lab37 使用原调频策略。

Lab37 在 probe 保持 CHG_EN 初值。采用普通版的 DPDM 中性复位、BC1.2 重新识别、约 2 秒分类与 DCP 升压信号，不发送电池 PE 脉冲，不改充电电流和恒压。只允许受电、非主机、无故障且测得电池电流为零时申请。早期识别不确定可在 USB 控制器就绪后复查一次。需实测 VBUS 连续两次符合 8.1–9.9 V 才确认。实机供电及无线性能仍需单独验证。

## 复核

- Ubuntu 按 [Lab89E 构建顺序](LAB89E.md) 改用 port/lab90。设置 Q10_INIT_FILES，运行 kernel.sh、stage.sh。Windows 运行 image.ps1，传入 q10-image.arm64 后执行 build.sh。依赖原来的 Lab86 根目录、Lab56 和 Lab61 工具及旧版签名测试镜像。加速控制接口保持 Lab89 协议。
- 对实际编译树运行 test-cap.py、test-direct.py、test-power.py、test-early.py 及既有角色和隔离测试，见 [guards.log](../out/lab90/guards.log)。构建中运行 [记录与导出测试](../port/lab90/test-zero.py)，见 [release.log](../out/lab90/release.log)。
- 设置 Q10_NET_OUT 为 out/lab90 的绝对路径，运行 port/lab89/repeat-net.sh。用 Node 检查 test-page.cjs、test-ui.cjs 和 port/lab89/view_test.js，见 [views.log](../out/lab90/views.log)。
- Windows 运行 pack.py，生成器使用 tools/Q10Pack/build.ps1 -P20Lab90。运行 check-wpf.ps1、generate-update.ps1 -CheckOnly、check-pack.ps1、check-reserve.ps1 和 [verify.py](../port/lab90/verify.py)。增量包仅更新双 boot 和根分区。未接入实机，未读取设备身份或进行刷写。
