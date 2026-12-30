# L89D 三版本与 9 V 输入协商

本地测试包见 [生成器](../out/q10pack/Q10Pack-P20-Lab89-Direct37-Dock.exe)、[使用说明](../port/lab89-compat/说明.txt)和[离线校验](../out/lab89-compat/verify.log)。用户确认原 L89 网络正常，L89D 还没有实板验收。

## 变更

三种启动镜像共用同一内核及配套模块和根镜像。沿用 L89 的 44 分区布局、SIM 诊断、PPE 隔离和调速程序。普通版选 telemetry，P16 选 p16legacy，Lab37 选 p16-lab37。两个直供版本使用原支线的 [USB 角色判断](../port/lab73-compat/direct-role.h)，支持外部供电 USB 网卡和单独确认的受电扩展坞模式。内核中 lab73 是 P16 兼容策略标识。普通版不可用扩展坞专用模式。三种版本不能混用旧版镜像。

用户的 q10-9v-fix.zip 针对早期 PRODUCT20 的脚本协议。L89 已内建 q10_power，内核 probe 后立即调度识别。普通版 q10-charge 只读取状态，不能用旧脚本在该接口反复发送 detect 和 request9。旧补丁的读数缺失判断也会把读取失败当成无电池。采用以下改动。

- [普通版内核策略](../port/lab89-compat/power.py)在控制器准备就绪后识别供电，挂载后由[早期脚本](../port/lab89-compat/early.sh)识别出厂配置。自定义、恢复或缺失配置等待 S15。原三次重测后，对同一条持续未分类的输入，状态 0、3、6 在符合条件时再等待约 12 和 45 秒各检测一次。保留原 SDP 空闲复核，不触碰活跃 USB 数据会话，CDP 不走新增路径。
- [仅供电条件](../port/lab89-compat/supply.inc)和[控制器改动](../port/lab89-compat/input.py)区分温度输入开路与硬件读取失败。两次有效开路读数不会将设备判为没有电池。普通版在专用充电器上可先关闭电芯充电、重新采样，核实供电条件后通过原有 D+/D- 路径尝试 9 V，不发送 PE 脉冲。仅供电模式保持至本次启动结束。结温、角色、温度输入 ADC 错误、故障及回读检查仍生效。两次有效电压读数才会进入已验证状态。不能仅凭 input_only、request_ms 或一次采样判断实板充电状态。
- 依据 [RT9467 DS-02 第 22 页](https://www.richtek.com/assets/product_file/RT9467/RT9467_DS-02.pdf#page=22)，关闭 CHG_EN 可以保留输入向系统供电的路径。芯片资料不证明目标板、引导程序或外部电源在实测中一定符合条件。
- [P16 早期服务](../port/lab89-compat/q10-p16-sink)只在 P16 标准策略、USB 已就绪、允许的模式和快充配置下启动。Lab37、固定主机和受电扩展坞均排除。Lab37 不设电芯恒压、补偿或快充，严禁接电池。

## 证据和限制

- [保护逻辑测试](../out/lab89-compat/guards.log)编译本次构建树的关键函数并模拟 I²C 和 USB，覆盖 407 个 TS 输入、34 组互锁故障、双采样验证、断开、过压、欠压、过温、充电使能恢复、角色变化、36 种早期配置及 832,680 组直供输入。覆盖了单流隔离、键复用和切换回归。该环境不能验证真实电路或充电波形。
- [根镜像构建和回读](../out/lab89-compat/release.log)包括 84 种 S16 条件、ARM BusyBox USB 启动、RPC、网卡入桥、25 组加速切换、50,000 次速率边界、旧版拒绝与 2811 项回读。解包文件与 L89 的调速器及硬件控制器逐字节相同。解包后的 LuCI 视图已核对扩展坞、Lab37、仅供电提示、SIM 导出及转发。
- [六轮 ARM 测试](../out/lab89-compat/net-runs.log)采用无外接网卡的虚拟机。首次间隔发包测试中，提供负载约 2.6 Mbps，小于 4.48 Mbps 的限速，未出现预期回退，保留[原始记录](../out/lab89-compat/first-paced.log)。间隔不变，每组改为 10 个包后，两个负载各三轮通过相同的起速及回退断言。实际吞吐需要在 Q10 上测量。
- 三个选项逐一核对 GUI、增量和临时全量输出、设备树、签名、包内摘要和分区表。全量测试仅本机临时使用，不纳入分发。未使用真实设备或对外发送文件。

## 复核路径

1. 在原 L89 构建环境配置 Q10_INIT_FILES，使用 `Q10_L89_DOCK=1 bash port/lab89/kernel.sh`，然后运行 `bash port/lab89-compat/stage.sh`。本次先完成独立内核编译，再增量重编供电驱动和 initramfs。Module.symvers 一致，重新执行内核收集和地址测试。
2. Windows 运行 `port/lab89-compat/image.ps1`，同步 q10-image.arm64。Linux 运行 `bash port/lab89-compat/build.sh` 并保留 release.log。用 `Q10_NET_OUT="$PWD/out/lab89-compat" bash port/lab89/repeat-net.sh` 获取独立记录。
3. 对本次实际内核树运行 test-power.py，test-early.py 另传根目录。把这两项和原支线 test-role.py、L89 test_isolation.py、L88 test_handoff.py 的输出汇入 guards.log。对根文件系统运行 test-ui.cjs 和 L89 view_test.js。
4. Windows 运行 `python port/lab89-compat/pack.py --verify-only` 复核已签名结果。使用 `tools/Q10Pack/build.ps1 -P20Lab89` 和附加 -Test 的构建，运行 L89 generate-update.ps1 -CheckOnly、L89D check-wpf.ps1 及 check-pack.ps1。将嵌入检查、全量测试和实际增量输出记录为 embedded.log、check-full.log、updates.log。最后运行 `python port/lab89-compat/verify.py`。历史 [L89](LAB89.md) 的双版本校验记录仅对应旧包。
