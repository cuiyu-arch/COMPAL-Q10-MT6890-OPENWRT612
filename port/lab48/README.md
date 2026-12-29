# Q10 P20 Lab48

基于 Lab47 的实验版。刷机范围、备份和切换方法见 [说明.txt](说明.txt)。本地打包物含设备相关数据，请勿上传。默认 Nightfall、简体中文、FW4 软件卸载和自动充电电流。

## Lab48 自动跑分和 PPE

- CPUMARK 改用三个连续 15 秒的 CPU 时间差分，每个窗口至少 90% 空闲。移除平均负载门槛，保留调频、温度和供电保护。LuCI 显示等待原因和窗口进度。
- PPE 控制器检查 netifd 的 cellular、已上线的 cellular6 和 FW4 流表。内核控制值 0 暂停，2 和 3 分别选择 ccmni2 和 ccmni3。通道切换使待绑定记录失效，硬件标签与选中通道不符时拒绝新绑定。按原绑定归属分别累计字节和包数。
- PPE1 共享建表阈值在启用期间从 30 调到 8。保留寄存器高位和 ASSURED 等准入检查，写入后回读核对。实机需复测 IPv4、IPv6、吞吐和短连接，检查 `wan_channel`、`bind_rate`、`channel_miss` 和两条通道的字节增量。
- 见[实测与限制](../../docs/LAB48.md)。完整镜像尚待上板验证。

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

在项目根目录执行。沿用 Lab28 内核和根文件系统基线、P20 签名脚本与 Lab44 运行库。Windows 侧执行 python port/lab48/prepare.py 后进入 out/lab48/taier 执行 go test ./...，再设置 CGO_ENABLED=0、GOOS=linux、GOARCH=arm64，执行 go build -trimpath -ldflags "-s -w" -o ../q10-taier-meter . 并将结果传至 Linux 同名输出目录。

构建缓存位于 out/lab48。vendor.tar 包含 OpenWrt 的 rpcd d99f703e、ubus 24864e78、libubox ff13b89e、uci 66127cd7、json-c 0.18、musl 1.2.5 和 iproute2 6.12.0 源码压缩包。分别解到 src，保留 rpcd.tar.gz。theme.tar.gz 用上面固定提交执行 git archive -o theme.tar.gz HEAD luci-theme-nightfall LICENSE NOTICE 生成。lmo.tar.gz 包含 LuCI openwrt-25.12 分支 modules/luci-base/src 下的 po2lmo.c、lib/lmo.c 与 lib/lmo.h。编译 po2lmo 只需要 lmo.c 中的 sfh_hash。

~~~sh
cd out/lab48
tar xf lmo.tar.gz
cd lmo
sed -e '/^#include "plural_formula.h"/d' -e '/^uint32_t lmo_canon_hash/,$d' lib/lmo.c >lib/hash.c
gcc -O2 po2lmo.c lib/hash.c -o po2lmo
cd ../src/musl-1.2.5
CC=aarch64-linux-gnu-gcc ./configure --target=aarch64-linux-musl --prefix="$PWD/../../musl" --disable-shared
make -j8 AR=aarch64-linux-gnu-ar RANLIB=aarch64-linux-gnu-ranlib
make install AR=aarch64-linux-gnu-ar RANLIB=aarch64-linux-gnu-ranlib
cd ../../../..
bash port/lab48/build-tc.sh
bash port/lab48/build-rpc.sh
bash port/lab48/kernel.sh >out/lab48/kbuild.log 2>&1
bash port/lab48/build.sh >out/lab48/firmware.log 2>&1
bash port/lab48/test-firmware.sh
sudo unshare --mount --net --propagation private sh -ec '
 mount -t tmpfs tmpfs /run
 mount -t tmpfs tmpfs /tmp
 mount -t sysfs sysfs /sys
 bash port/lab48/test-sqm.sh
 python3 port/lab48/test-rpc.py'
~~~

Windows 取回镜像、设备树、配置、测试报告与 LuCI 文件，执行 stage.py、tools/Q10Pack/build.ps1 -P20Lab48、generate-update.ps1。使用 release.py 对生成目录做签名检查并输出打包器，verify_release.py --update-only 对照 NAND v1 逐分区复核。不要用旧镜像搭配本版散列。
