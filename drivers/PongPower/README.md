# PongPower native iOS18.6.2 /22G100（SM8475）

## 已接入的代码

- `PongAdsp.cpp`：手机自身 signed ADSP 固件、PAS1、40 MiB 预留内存、SMP2P、GLINK、ready/fatal 通知和有界等待。
- 实际 SMEM `80900000/200000`、TCSR mutex3 `1f43000`、IPCC `ed18000` / INTID261、AOSS `c300000`。不使用 Sheng 的 SM8550 IPCC、固件或 PAS36 DTB。
- 通过 `gPhysBase/gPhysSize` 检查 DarwinBoot 实际 RAM 所有权；若覆盖 ADSP carveout，停止加载，不覆盖 XNU RAM。
- 电源请求与 WLAN 共用 APSS active TCS4 的 IOLock；GPU 的 active TCS3 保持独立。只保留启动 minima，不在 handover 时降掉共享电源投票。
- `PongBattery.cpp` / `ShengBattmgr.c`：沿用 UniXNU 协议 API，以 NothingOSS `qti_battery_charger.c` 的单电池属性编号解码；不访问 Xiaomi BOARD_GET 扩展、不写充电限值。
- `PongAudio.cpp`：`adsp_apps`、APM speaker/playback graph、TFA9873 配置、独立 SID1801 DMA 和输出环；只有真实初始化完成才发布 `PongAudio`。尚无真机播放成功记录。

## 板级音频约束

Pong 是 TFA98xx 双功放（I2C `a94000`，地址 `34/35`）及 WCD938x，不能加载 Sheng CS35L43 功放配置。实际 `pinctrl-0` 是 qupv3_se13_i2c_active，GPIO48/49、qup13 mux1、pull-up / 2mA；GPIO52/53 不属于这条总线。复位为 GPIO1/89；本机 DT 未设置 `reset-polarity`，Nothing 驱动默认高电平有效，必须 HIGH 10ms 后 LOW 10ms 释放。此前反向序列将功放一直保持在复位状态。PCM 为 tertiary MI2S SD1（本机 DT rx-lines=0x2）；SD0（tx-lines=0x1）属于反馈，不能用于播放输出。只应用本机容器中的易失性 speaker 配置，不运行校准或写工厂 MTP。仍需真机确认 LPASS 时钟、DMA 周期完成及匹配 Darwin24 的 HAL。CPU 调频/系统睡眠回调尚未接入；保留当前固件策略。

## 构建与输入

`scripts/build-pong-power-native.py` 产生 `libPongPower.a`，由主构建脚本 force-load，`ArmDTPlatform` 在 CPU nubs 已发布后调用。电池 metaclass 延后注册，避免 prelink 静态初始化顺序依赖。

`CONFIG_XNU_PONG_POWER`独立编译和启动电源/ADSP/音频。打包器只在该开关启用时添加 `pong_adsp=2`、`pong_audio=2`。HAL由 `refresh_runtime --enable-audio-hal` 或 `refresh_ui --enable-audio-hal` 安装为现代 `.driver`；工厂提供真实接口，实际端点Ready后才枚举设备。内核仅提供control/output两个内存类型和输出start/stop，不创建capture环。本机 `adsp.mbn` 通过 `refresh_runtime --power-firmware DIR` 放入 `/pong/firmware/adsp.mbn`，也可用 `pong_adsp-fw=/absolute/directory` 选择显式目录；固件不放入Git。

macOS USB Host 构建也使用这套 PAS1/GLINK 传输。macOS 从内核专用启动设备树读取压缩的签名 ADSP 固件，并用 XNU 管理范围和排除表检查 40 MiB carveout。macOS 在 `PMIC_RTR_ADSP_APPS` 上读取 UCSI 角色。

macOS 27.3 的扬声器接入复用 Pong 的 TFA9873、tertiary MI2S 和
AudioReach 播放路径。用 `PONG_AUDIO_CONTAINER` 指定本机原厂
`tfa98xx.cnt` 编译 `PongMacAudioService`，以 `pong_audio=1` 启动。
服务在实际 APM 图和 DMA 映射成功后发布输出环。若没有 UEFI 音频保留区，
内核尝试分配 4 GiB 以下的连续缓冲区，失败时停止音频初始化。
`scripts/build-pong-native-hal18e.py --macos-sdk` 生成标准
`PongNativeAudio.driver`。macOS 通过 `/Library/Audio/Plug-Ins/HAL`
加载此播放插件。扬声器发声仍待真机验证。

RPMh和APPSSMMU lease由独立 `PongPlatformResources` 提供，不再定义在无线对象内。GPU/Wi-Fi/音频共享唯一 `libPongSmmu4K.a`；SID1801使用与其他客户端相同的禁用context编程、回读和TLBSYNC顺序。公开来源及私有输入路径见 `configs/pong-native-sources.toml` 和 `local.toml.example`。详见[源码审计](../../migration/ipados18/services74-source-audit.md)；HAL加载和服务发布仍不是实际PCM发声证据。

参考：UniXNU 官方 `docs/zh/porting/power.md`；UniXNU-sheng `0e1f6e5` 的 Qualcomm 协议/服务结构（保留原 BSD-2-Clause-Patent 声明）；NothingOSS `android_kernel_msm-5.10_nothing_sm8475` `sm8475/t` 的 PAS 与电池驱动。

构建成功只说明接口完成链接；需下一轮 REC 日志确认 PAS、通道响应及真实电池服务发布，不能据此声称已经出声或硬件已可用。

services45 已实际读出 0x34/0x35 两个功放 revision=0xb73，并完成
SID1801 的 DMA 映射，尚未完成 graph。services46 合并官方 power.md
所引用的 UniXNU-sheng 552b674 的 GLINK 大 intent 保留修复；已占满的
小空闲 intent 不再挤掉 graph 命令申请的大 intent。同时内存映射命令
等待真实 MEM_MAP_DONE/handle，不能把普通 ACK 当成映射完成。HAL 继续
在 staged 目录，未据此宣称系统播放已接通。

## Native22G100 microphone work (services311)

The actual WCD938x TX SoundWire1.7 master uses Pong's GPIO43, PMIC rails,
slave1/DP1, masterDP2 and LPASS TXdec2 route. Factory TX port configuration
marks HCONTROL and word-length fields invalid/omitted; it does not write
`0xff` to those registers. The driver now follows that distinction while
retaining readback of the configured interval, offsets, lane and channel.
Native input publication still requires100 real nonzero READ_DONE periods
and successful DMA retirement. A compiled capture path is not a recording
result. Speaker playback and microphone qualification are independent.

## Handset capture routing (services342)

The factory Pong handset path now includes AMIC1/ADC1 and AMIC5/ADC4,
SoundWire lanes1/2, masterDP2ch1/DP3ch2, TXdec2/3 and CodecDMA TX3mask12.
The actual48k S16 stereo completions are downmixed to the native mono input.
Hardware acknowledgements, matched nonzero PCM and successful stop/retirement
are still required before publishing the microphone. Kernel compilation passed;
nonzero capture and receiver acoustics remain device qualifications.

383 moves the selected CoreAudio host-clock handoff into the native audio
UserClient open path. The build derives the exact22G100 image UUID/getter/
literal from audio_clock_source; the current source kernel provides only
the caller task's real shared-region slide. The driver verifies those
mapped bytes before adapting the single clock literal to actual mach
frequency, following Sheng. The old injected clock thread/conversion
interpose and firstboot SpringBoard volume restore are removed. Clock
handoff errors remain real; successful compilation does not qualify PCM or
speaker output. Output start/stop share the physical route selection gate.

388 adds the standard UniXNU/Sheng AudioServerPlugIn boundary as a native
IOAudio2 client, in `hal/PongNativeAudio.c`. It uses only the real Speaker
UserClient/status/PCM/control contract and does not inject/rebind/replace
native process code. Standard HAL float conversion/timestamp callbacks stay
in the plugin; real clock, gain, stream, route and DSP ownership remain in
kernel IOAudio2. The unused old custom PongAudioUserClient is removed.
The original BuiltinAudioPlugin alone did not open this Speaker route in387;
the user confirms silence. Microphone and receiver/voice media are still
unqualified. See the device record for actual388 results.

393's standard HAL consumer connects only its actual native output port to
MediaExperience's existing route manager, after UID/connected-port discovery.
Selected22G100 native API ABI is qualified; no native method, instruction or
callback is replaced. The native result/reason remains authoritative. This
is the allowed HAL/native-consumer boundary, with kernel gain/PCM/DSP
ownership unchanged.392 still had no StartIO/audible output; qualification
of this route request and physical speaker remains a device result.

## Native HAL discovery, source candidate407

The standard AudioServerPlugIn waits for genuine IOAudio2 Speaker publication
through IOKit matching notifications. It exposes an empty device list until
real open/maps/native clock succeed, then notifies the original host outside
the connection lock. Failed timeline validation retires its two owned
mappings. The client images and methods are unchanged. Host compilation
passed; deployment is held and audible playback/capture/receiver remain
unqualified.


## Native RFS boot prerequisite, source520

The modem's readiness query now checks actual separate native Data, owned RFS
directory, both exact prepared seed files and the22G100 newline marker through
owned VFS vnode/mount/type/uid/mode/size/read observations. A regular marker
alone is insufficient. Every vnode reference is released. Bootstrap publishes
the marker only after both actual seed inputs/destinations and real copy/fsync
results succeed. This is storage preparation, not Apple boot/activation/SIM or
network success. The optional PAS worker retains its bounded120s wait and actual
errors. Original BBU/context/refs process patches are retired from the device
repository. Source is uncompiled; no native/device operation or hardware
qualification is claimed.
