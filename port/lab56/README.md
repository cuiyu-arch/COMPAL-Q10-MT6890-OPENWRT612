# Q10 P20 Lab56

基于 Lab55。保持 USB 数据口初次连接时序。启用快充后，对没有主机活动的普通 SDP 在进入数据模式约 18 秒后复检，仍为 SDP 时再间隔约 60、180 秒，最多自动复检三次。已检测到主机活动或 CDP 的连接保留数据模式。复检连续两次识别为 DCP 后才进入快充判断。请以实测电压为准。
普通电池版在专用充电口连续三次协商失败后，若仍为 5 V 且保护条件满足，可间隔 2 分钟、15 分钟追加两轮。P16 保留原策略。
拨号初期每秒检查注册状态。已建立的蜂窝接口持续掉线 8 秒后检查注册，至少再确认 2 秒，排除通话、用户停用和配置变更后尝试恢复。保留基带自动选网和现有锁频设置。未改变基带固件，未排查 0x1D 根因。仅完成离线验证，尚未上板。

沿用 Lab55 的功能
默认启用 Q10 PPE 下行硬件加速，保留 FW4 软件回退、Nightfall 和简体中文。

- 主 AP 的第 3 个发送队列使用 fq_codel，保持四个 WMM 队列独立。仅接管原始四队列布局。保留 96/48 驱动水位，fq_codel 容量 512 包，目标 5 ms，周期 100 ms。其他三条队列保持原策略。
- 收到 Wi-Fi 客户端离线事件后，按目的 MAC、绑定代次和流表内容核验并回收。保留两秒仅用于识别丢弃包的记录，重新关联后允许新连接接管。系统 → PPE 诊断可查看回收、迟到、跳过、阻止重绑及无线队列丢弃计数。

- 普通电池版将 RT9467 的标称恒压上限保持在 4.20 V。芯片在 0 至 85 ℃ 的调节误差为 ±1%，正偏差时可能达到 4.242 V。仅适用于能接受这一范围的电池与保护电路。保留芯片已有的较低设定，关闭正向 IR 补偿。供电管理显示实际回读值，100% 仍需硬件充满状态确认。P16 无电池版保持原策略。

沿用 Lab54 的功能

- 5 GHz 无线高负载延迟实验。AP 单队列暂停和恢复阈值从 192/96 包降至 96/48 包，发送队列长度从 256 降到 128。PPE 接收每次最多处理 32 包，耗尽预算时下次先服务另一条环形队列。观察 full0、full1、wifi_busy 以及下载期间网关延迟和吞吐。
- 地库失去服务后，监测原互联网接口 ccmni2 或 ccmni3 的实际状态。开机 90 秒后启用，持续掉线约 30 秒且连续两次确认注册、通话空闲时，尝试通过 netifd 恢复蜂窝数据。此动作会重建数据会话，可能改变公网地址。不会因单次测速失败、域名故障、单独缺少 IPv6 默认路由或切换 4G/5G 就执行。
- 关闭移动数据、正在通话、升级、基带异常或网络配置待应用时跳过。持续故障按 2、5、15 分钟退避。执行 touch /tmp/q10/no-link-recovery 可临时禁止该恢复，重启后恢复默认。系统日志查 q10-cell-watch，内存事件文件为 /tmp/q10-wifi56/cell。
- IPv6 TCP 首包即确认关闭时，对同一代、同一通道、地址端口及出口完全匹配的迟到包增加 1 秒丢弃窗口。short6 记录命中。拒绝缺少绑定代次和带 SYN 的收尾包。保留未知归属硬错误保护。
- 上行实验第一阶段默认关闭。仅在 PPE 已激活时可执行 echo 1 > /proc/q10_ppe_up_probe 开启，写 0 关闭。暂停或更换通道时清除。当前只在内存中构造候选表项，核对真实基带发送路径，不向硬件发布，不增加硬件流量，实际上传继续走软件。

沿用的功能

- 针对旧版 IPv6 TCP 关闭时 98 字节 PSH/ACK 误触发全局停绑的问题，补充连接跟踪消失、硬件表项失效和关闭状态并发变化的处理。校验原绑定代次、出口、通道、地址和端口。只对可确认的迟到包做单包丢弃，历史记录不能用于转发。
- 已确认关闭且曾接收正常包的流保留 20 秒识别窗口。未观察到关闭时，仅使用最近 1 秒的正常收包记录。迟到包不延长窗口。身份异常仍保留硬错误保护。
- 延续 Lab52，无线接收在四核机型上由 CPU1、2、3 分担，保留显式关闭和全核设置。诊断页新增各核 softnet 累计丢包。按相同时间比较增量。
- 从 PPE 切回 FW4 时先停止新绑定，再校验并回收本机建立的 PPE1 表项。USB 拔线仅清理对应出口。已复用的键跳过，桥接层拦截发往已离线固定 USB 主机地址的未知单播。
- 固定 USB 主机的 TCP 候选流若已观察到至少两个大下行包，将大上行包回退阈值从 12 提到 24，仍最多等待 3 秒。USB 离线后跳过对应的候选包复制。新增软件卸载、标记和 NAT 等原因计数。
- 三灯按本机 DIY 灯板实测配色。开机仅跑一轮，上绿、中绿、下红依次亮 0.5 秒，每次熄灭 0.25 秒再继续。
- 上灯显示电池。低于 20% 蓝双闪，20% 到 60% 蓝色长闪，高于 60% 或充满绿常亮。充电时绿慢闪，测得低充电电流时改蓝慢闪。无电池且识别为 SDP 供电时蓝色等间隔闪烁，其他直供状态熄灭。
- 中灯显示 Wi-Fi。任一频段开启为绿，两个频段都关闭为红。下灯持续显示蜂窝状态，每 2.5 秒为一轮。无服务红单闪、4G 红双闪、5G 红三闪、3G 红常亮。
- 无电池直供时顶栏切换为插头，按 USB 输入电压乘电流估算功率，含转换损耗和外设耗电。无有效读数时显示 — W。

[变更、刷机及备份](说明.txt)

## 延续 Lab46 测速与连接诊断

- q10-taier 先写入确认回复，关闭继承的标准输入和输出，再派生测速任务。fd 9 继续持有互斥锁。rpc-reply.py 在直接子进程结束时排空非阻塞管道，避免等待无关后台进程。新回归用例让后台进程继续持有标准输出和错误输出。
- prepare.py 将原有的三个识别请求依次限制在每次 1.8 秒，校验地址格式，保持 HTTPS 优先。单个节点匹配请求最多 3.5 秒。识别、匹配和排队各有独立状态。完整测速完成或普通失败时执行一次 diagnose.go 的连接检查。强制超时退出和 probe 选点模式不做检查。
- 结束检查并发测试主入口域名解析、IPv4 与 IPv6 公共 DNS 地址的 443 端口、此次使用的泰尔控制入口 TCP 端口。不发送 HTTP 请求或测速内容。探测使用系统路由，可能受代理和策略路由影响。仅检测到网卡 UP 不能证明蜂窝外网可用。失败不能单独证明断网。
- Lab45 上手动重拨后测速恢复，随后仍观察到首选入口连接超时、两个备用入口可达。重拨同时改变了数据会话和接口，尚不能确定是服务端、运营商还是设备路径导致。保留 FW4 软件卸载，未引入自动重拨。
- go test 默认跳过实机诊断。用 GOOS=linux GOARCH=arm64 go test -c 编译 ARM64 测试程序，临时放在 Q10 上，设置 Q10_CHECK_LINK=1 并传入 -test.run '^TestDeviceDiagnostics$' -test.v 可单独验证查询结果类型和等待上限。

## 修改与复核

- rpc-reply.py 修补 rpcd d99f703e 的 exec 和 plugin。Lab44 栈显示回复缓冲区为空，不能从单个栈还原首次清空原因。test-reply.c 检查空指针和零初始化缓冲区，test-rpc.py 在隔离 ubus 上检查并发、超时及会话保留。
- q10-sqm 仅接管蜂窝数据接口，双向 CAKE 默认使用设定速率的 90%。test-sqm.sh 使用 Linux 主机 tc、虚拟网卡和独立网络命名空间。未在 Q10 测量吞吐、CPU 或负载延迟。既有硬件连接需关闭或老化。
- 泰尔测速展示识别接口返回的 IP，各测试方向使用半秒采样，含预热。test-trend.cjs 复查打包页面。供电页、RPC 和驱动均移除手动电流试验。
- [Nightfall 1.30.33](https://github.com/Nikolai752/nightfall-openwrt/tree/b870d7f14526786fab880aced462f0ef7bac456d) 由 nightfall.py 装入并验证中文目录。保留 Q10 概览，未装监控服务，个性化仅本地保存。许可证和修改声明位于固件 /usr/share/doc/luci-theme-nightfall。

## 构建记录

在项目根目录执行。沿用 Lab28 内核和根文件系统基线、P20 签名脚本与 Lab44 运行库。Windows 侧执行 python port/lab56/prepare.py 后进入 out/lab56/taier 执行 go test ./...，再设置 CGO_ENABLED=0、GOOS=linux、GOARCH=arm64，执行 go build -trimpath -ldflags "-s -w" -o ../q10-taier-meter . 并将结果传至 Linux 同名输出目录。

构建缓存位于 out/lab56。vendor.tar 包含 OpenWrt 的 rpcd d99f703e、ubus 24864e78、libubox ff13b89e、uci 66127cd7、json-c 0.18、musl 1.2.5 和 iproute2 6.12.0 源码压缩包。分别解到 src，保留 rpcd.tar.gz。theme.tar.gz 用上面固定提交执行 git archive -o theme.tar.gz HEAD luci-theme-nightfall LICENSE NOTICE 生成。lmo.tar.gz 包含 LuCI openwrt-25.12 分支 modules/luci-base/src 下的 po2lmo.c、lib/lmo.c 与 lib/lmo.h。编译 po2lmo 只需要 lmo.c 中的 sfh_hash。

~~~sh
cd out/lab56
tar xf lmo.tar.gz
cd lmo
sed -e '/^#include "plural_formula.h"/d' -e '/^uint32_t lmo_canon_hash/,$d' lib/lmo.c >lib/hash.c
gcc -O2 po2lmo.c lib/hash.c -o po2lmo
cd ../src/musl-1.2.5
CC=aarch64-linux-gnu-gcc ./configure --target=aarch64-linux-musl --prefix="$PWD/../../musl" --disable-shared
make -j8 AR=aarch64-linux-gnu-ar RANLIB=aarch64-linux-gnu-ranlib
make install AR=aarch64-linux-gnu-ar RANLIB=aarch64-linux-gnu-ranlib
cd ../../../..
bash port/lab56/build-tc.sh
bash port/lab56/build-rpc.sh
bash port/lab56/kernel.sh >out/lab56/kbuild.log 2>&1
bash port/lab56/build-wifi.sh >out/lab56/wifi.log 2>&1
bash port/lab56/build.sh >out/lab56/firmware.log 2>&1
bash port/lab56/test-firmware.sh
sudo unshare --mount --net --propagation private sh -ec '
 mount -t tmpfs tmpfs /run
 mount -t tmpfs tmpfs /tmp
 mount -t sysfs sysfs /sys
 bash port/lab56/test-sqm.sh
 python3 port/lab56/test-rpc.py'
~~~

Windows 取回镜像、设备树、配置、测试报告与 LuCI 文件，执行 stage.py、tools/Q10Pack/build.ps1 -P20Lab56、generate-update.ps1。使用 release.py 对生成目录做签名检查并输出打包器，verify_release.py --update-only 对照 NAND v1 逐分区复核。不要用旧镜像搭配本版散列。
