# 22G100 设置白屏与 AW20036 Glyph

## 实际故障

services220 的真实 CommCenter crash 位于 DATA.ServiceController：ApplePDPHelperInterface::registerFilterRuleCallBack 将空 getInstance() 结果传给 callAsyncScalarMethod，pthread_mutex_lock 访问地址0x8后 SIGSEGV。真实 Preferences watchdog 主线程停在 CoreTelephony 同步 XPC 请求；因此不能把白屏当成 GPU 故障。原生 QMUX 两通道已注册、43个实际 QRTR 服务仍在线，但没有原生客户端打开。

## 修复

仅在 CommCenter、确切 ApplePDPHelper UUID a31175c9-d684-3287-b09a-a385269eccea 下，为 registerFilterRuleCallBack 的原始 PAC 函数安装空 this 检查。无数据面对象返回其原生 bool false 分支，非空对象继续原始 PAC trampoline。不发布假的 AppleIPAppender，不将未接通的 PDP 操作改成成功，不修改 SIM/激活/射频状态。保留 Preferences 五项物理蜂窝能力与未知 MG 原始绑定。

## Glyph

实际 Pong DT 的 AW20036 位于 QUP0 SE5、0x994000、I²C0x3a；GPIO206/207 mux1、reset GPIO44 active-low、IRQ GPIO60。GCC vote 为 wrapper0 AHB bits6/7及SE5 bit15，RCG0x27618。使用实际已有19.2MHz TCXO DFS entry，不写未知PLL配置。

独立可选 worker 等待15秒后核对 I²C firmware 和 chipID0x18，按 Nothing 原厂电流代码5与逐通道平衡设置全部 Glyph 灯段，fade128；原厂未连接/禁用的通道不强制过流。每次传输均有超时/取消/中止，失败记录 SKIP 并保留正常启动。`pong_glyph=0` 可关闭。该总线与音频TFA所在QUP1 SE13独立。

公开参考为 NothingOSS/android_kernel_msm-5.10_nothing_sm8475 的 c402fcdb3a1523d10b15ef1123bced45456f7592，实际 DT 及 leds-aw20036、gcc-waipio、pinctrl-waipio 的寄存器事实。私有固件/原生二进制与派生ABI仅保存在本机。

## 资格

主机内核及运行库编译完成，设备结果待本轮日志。新增 Glyph 的 PASS 是寄存器/传输完成，不等于用户目视亮度确认。完整 ABM 与 IPA5.1/GSI3.0 数据通路仍在接入；不宣称蜂窝联网。Data、Wi-Fi、USB配对、GPU以及用户关闭锁屏音效的偏好保留。

## 实机反馈与后续

用户确认蜂窝网络选项已出现，但Glyph没有亮。REC控制日志实际为chipID0x18、全部I²C命令ACK；这只证明总线传输，不能作为灯亮证据。对照用户提供AW20036_Driver_Qcom_v1.5.0及芯片V1.5说明，发现SW reset后仍休眠，page1..5写入无效；下一版改为先SLPCR=0、等待1ms，再以page4成对写DIM/FADE。

221的CommCenter已越过filter注册，但另一路callStructMethod仍对空对象调用；还有TelephonyBasebandCreateController因未发布AppleBaseband而原生assert。222针对实际null receiver返回真实IOReturnNotReady，并增加由真实PAS/ready状态支持的AppleBaseband控制器；未实现的复位/SPMI/数据操作仍返回不支持，不伪造成功。
