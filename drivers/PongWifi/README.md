# Pong QCA6490 Wi-Fi

Pong 的 SM8475 / QCA6490 使用 PCIe0、MHI 和 ath11k。(https://unixnu.com/zh/porting/network)

## 接入

- `configs/pong-wifi-sm8475.json`：从本机 REC DT、PCI sysfs 捕获的板级输入。
- `PongWifiPlatform.cpp`：Pong 的供电、PCIe/PHY、BAR、独立 SID `0x1c01`、
  native 4 KiB 页表和 MSI；UFS 就绪后再取得独立 context bank，保留 UFS 的 SID/队列。
- `ath11k/PongAth11k.c`：实际 Linux v7.0.14 ath11k PCI/MHI/QMI，连接 UniXNU 的 station ABI。
- `PongWifiNet.cpp`：Darwin 24 ifnet、Apple80211 ioctl、RX/TX 和网络事件。
- `PongMacEthernet.cpp`：macOS 27.3 原生 `IOEthernetController` 和 `IOEthernetInterface` 子类，复用 QCA6490 station。
- `scripts/build-pong-ath11k.py`：编译实际驱动；内部链接拒绝缺失实现，将 Linux shim 符号隔离。
- `scripts/build-pong-wifi-native.py`：编译板级/网络代码，合并归档并延后注册网络类。
- `CONFIG_XNU_PONG_WIFI=y`：构建并链接归档；`pong_wifi=1` 启动板级工作线程。

macOS 构建将 ath11k 常量和 Wi‑Fi 字符串放入 `__DATA_CONST`，保留
Mach-O C 字符串节类型，供内核链接器正确解析每条固件路径和日志引用。
C 驱动与 XNU 板级 C++ 回调使用相同的 arm64e 函数指针认证 ABI。
macOS 的 Apple80211 扫描支持指定 SSID、请求信道和完成事件。返回
26C5035r 的 0x8e8 字节 BSS 记录，附实际接收时间，并过滤过期记录。
macOS 的 `airportd` 使用该接口的专用用户客户端，沿用现有服务授权范围。
关联接收 Sheng 的 0x290 字节请求和 WPA2 密钥格式，按实际固件结果发送
0x21c 字节完成事件。DHCP 和数据流仍需真机验证。

APSS DRV2 使用 Pong DT 的 active TCS4，保留 GPU 的 TCS3。使用 SM8475 GCC
`0x7bxxx`、真实 PHY 表和 cmd-db `SN7` 带宽投票。CPU 和 SMMU 的 DMA 环使用
Normal-NC，页表独立保留。使用 DesignWare 控制器的 MSI 接收器，按 Pong DT
`int_global_int` 路由到 SPI140（GIC INTID172）；PARF MSI0 为 bit23。
端点 MSI 数据为 0..31，Linux shim 的 IRQ base 800 仅作内部编号。无需 GIC MBIS
或虚构 ITS 命令完成。MSI 目标有单独保留页；中断先清 receiver 和 aggregator 再 EOI。

固件来自本机 modem 中 `image/qca6490`，仅嵌入忽略的本地构建产物。
BDF 按 QMI chip/board ID 使用 Nothing CNSS2 的文件命名规则，AMSS 按
实际硬件 major 选择；不将 PCI revision 当成固件 major，不随机选择 board-data。
无线地址使用固件报告的地址，不伪造出厂 MAC。WPA nonce 使用 XNU `read_random`。

## 当前证据

真实 ath11k、PCI、MHI、QRTR、QMI、station 和网络代码已编译接入。
services80 已观察到 PCIe/SMMU/MHI/QMI 完成和 102 个通道注册，之后发生
MHI RDDM 固件崩溃；BSS 扫描、认证、地址配置及联网尚无成功证据。
只有 station 就绪且具有有效硬件 MAC 后才发布网络接口；失败记录原因并让 iOS 继续启动。
不会用空的成功实现替代固件、扫描或链接结果。

固件必须由 `prepare-pong-wifi.py` 从 Pong 当前活动槽的 modem 分区只读提取。
保留与 `qca6490` 同级的本地 `local-inputs.json`；构建器读取来源记录，排除调试数据库
和元数据，只嵌入无线固件及板级数据。Sheng 仅提供公共 station/shim 源码。
services81 将 MAC 启动移到 QMI 完成注册之后，固件崩溃会停止 dispatcher、结束挂起的
网络请求并保留 DMA，避免崩溃通知刷屏和对已停止固件的无限等待。实机结果见
`migration/ipados18/services81-wifi-firmware.md`。

services44 按本机 DT 的 `gdsc-vdd-supply` 补接独立 collapse vote：
`0x162128` bit0，PCIe0 GDSCR 为 `0x17b004`。启用时只清除此 consumer 的位；
不使用 Sheng 的 collapse 寄存器。按 Nothing `pci-msm.c`，PHY 源在 GDSC
开启时选择，PIPE 分支在 PHY 表和稳定等待后再启用；补齐 `xo.lvl=3`
参考时钟投票和训练前的 lane-skew/PARF 配置。实际 link/扫描仍待真机日志。

`PongWifiPci.cpp` 是早期的只接收现有 PCI 交接的辅助代码，完整路径由
`PongWifiPlatform.cpp` 负责；它不被额外当作另一个 PCIe owner 启动。

services46 对照官方 network.md 补接 `nw_wifi_set_events`：在
`nw_wifi_start/step` 前安装回调，ifnet 仍等真实 MAC/信道表就绪才发布。
补齐 PHY rate-change 根时钟的 GPLL0 父时钟 vote 和 lock 等待，以及
slave Q2A 分支的 halt 检查。Cape 与 Waipio 共用 Nothing 的 gcc-waipio.c；
其中 Cape fixup 改 PLL 操作和部分 UFS/SDCC 定义，不能仅凭文件名判定
整个 PCIe 寄存器表不适配。没有放宽 DLL/端点 ID/MSI/DMA 的成功条件。
services45 仍停在 DetectQuiet，下一轮链路和固件扫描结果待实际日志。

services47 保存 services46 的 DetectQuiet 日志后，对照 Pong 的实际 DT 和
Nothing 的 gcc-waipio.h/c，补齐第二路 aggregate NoC（ID9/vote bit11），
恢复 active CLKREQ/PARF PM 配置，保留正常电源稳定等待；真实链路建立后
再配置 Pong 的 type1 memory aperture。没有延长训练超时来伪造成功。
链路、MSI、固件和扫描结果继续以实际日志为准。

services60 对照 services59 日志的 DLL 未激活，显式启用 PORT_LINK_CONTROL DLL_LINK_EN，清除 FAST_LINK，并以确定的 Gen1 target 训练；不降低实际端点或 DLL 成功条件。尚待本轮真机链路与扫描结果。

## iPadOS 18 原生设置接口

22H374 的 IO80211 在接口节点打开 type 0 用户客户端。`Pong80211UserClient` 的 selector 0 将有界请求转给同一 Apple80211/station 实现，支持内联和 OOL 数据；不解引用调用方嵌入的地址。selector 1 表示已实现的标准 ioctl 转交，selector 7 不宣告未实现的快速路径。原自制设置页面及私有控制 API 已移除。热点扫描已在前版实机出现，原生设置开关、关联和 DHCP 仍待本轮设备确认。

391 completes the native InterfaceNamer command boundary for the real
self-named en0: validate the requested unit and registry entry/path, reject
unknown targets/commands, and publish IONetworkStack after the actual DLIL
and IO80211 registry interface exist. The previous unconditional success
stub is removed. This is a kernel service/native client contract; no wifid
or configd process code is changed. The userspace configuration helper is
still explicitly pending retirement until native naming completion is
observed; compilation alone does not qualify Wi-Fi reconnection.

## Native naming state, source candidate406

After real `ifnet_attach(en0)`, the published interface now exposes the
IONetworkingFamily `IOInterfaceState` registered bit0. It does not assert
radio power, association, IP configuration or client-open state. This
replaces the old userspace helper's manual InterfaceNamer/arrival DynamicStore
publication; configd and wifid own the original completion/power policy. The
helper source, build and launch job are retired from the device repository.
Host compilation passed; the user has held installation and boot, so native
client behavior after this change is still unqualified.

## macOS 27.3 原生网络

`build-pong-macos-network.py` 将控制器、接口、板级传输和 ath11k 链接进内核。本机 REC 固件压缩后随启动 ADT 交接，由 `PongMacWifiFirmware.cpp` 在板级传输启动前解包。构建使用 `IONetworkingFamily-188` 公共头文件，并对照 `26C5035r` 的内核集合校验两个基类的实例大小、继承方法地址和 arm64e 虚表签名。

`pong_wifi=1` 先发布原生接口，由 `IONetworkingFamily` 分配 BSD 接口和名称。macOS 控制器和 station 使用从同一台设备的 ADT 标识生成的本地单播地址，TimeSync 可以在关联前读取该地址。QCA6490 完成真实关联后才报告链路活动。接收帧交给原生接口，发送帧交给 station，Apple80211 命令复用共享处理代码。

macOS 扫描请求在进入共享处理代码前已经复制到内核缓冲区。扫描处理直接读取该缓冲区，启动射频扫描后通过 Apple80211 事件通知原生客户端。真机日志记录了 2.4 GHz 和 5 GHz 两轮扫描、40 条缓存结果以及客户端读取结果。系统界面的显示和关联需要独立验证。
