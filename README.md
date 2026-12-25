# UniXNU-pong

**简体中文** | [English](README_EN.md)

Nothing Phone (2)（Pong / SM8475）的原生 **iOS18.6.2(22G100 arm64e)** 移植。系统显示身份及屏幕／键盘等资源选择为 iPhone 15 Pro Max（iPhone16,2 / D84AP）；D84同版资源与Mav23原生基带输入已接入，当前原生代码ABI供体仍为 iPhone17,2 / D94AP，使用 Darwin24 / XNU11417.140.69、原生4KiB页面和PAC。旧18.7.10 arm64目标已退出当前构建，历史代码可通过Git历史查看。

[UniXNU](https://github.com/UniXNU/UniXNU) · [uefi-pong](https://github.com/Chengdong-Yu/uefi-pong) · [原生构建说明](kits/PongPlatform24/NATIVE_IOS18E.md) · [结构化记录](porting.toml)

## 硬件进度

| 部分 | Pong 配置及实际进度 |
| --- | --- |
| CPU / 内存 | SM8475，Cortex-X2 +3×A710 +4×A510；八核、PSCI/GICv3、19.2MHz timer、原生4KiB页面；物理12GiB，当前约9728MiB受管内存；原生22G100 arm64e/PAC启动已通过 |
| 屏幕 / 亮度 | 1080×2412、stride4320，桌面显示可用；120Hz请求已接入|
| GPU / Metal | Adreno730，Pong固件、Turnip、GMEM、Metal与硬件scanout已接入；每应用独立GPU地址空间 |
| 触摸 / 按键 | Goodix Berlin-D触摸与GPIO中断唤醒、原生HID手势、电源键及音量键接入 |
| UFS / APFS | 原生启动与可写UFS Data正常挂载于`/private/var`；实机Data已扩为128GB，系统更新按修改部分写入 |
| Wi-Fi | Pong QCA6490 / ath11k，PCIe、SMMU和原生系统接口接通；正常工作 |
| USB | SM8475 DWC3 / eUSB2，480Mbps；正常工作 |
| 音频 | ADSP、AudioReach、TFA9873双功放、原生IOAudio2输出与音量接入；WCD938x识别成功，麦克风采集与听筒通话路由待完成 |
| 电池 / 电源 | 原生电量、电压、电流、循环次数和外接电源状态接入；正常工作 |
| Glyph | AW20036灯带已实机点亮，支持开机点亮 |
| 文件 / 系统软件 | 原生iPhone应用与FileProvider真实容器目录接入；输入法数字切换和响应仍在修复 |
| 基带 / 蜂窝数据 | X65真实固件、GLINK/QRTR/QMI、SIM/IMEI、IPA5.1/GSI3.0初始化、WAN环及PDP网卡接线；真实SIM身份、网络注册、IPv4/IPv6会话和蜂窝专用HTTP200已观测；真实IMS已注册，原生通话／短信与通话音频仍在修复 |


主机编译、服务发布与真实硬件结果分别记录。

迁移仍处于源码阶段，全部迁移完成后再构建；旧的未安装产物已清理，当前无可安装候选。
载波配置源码已接入原系统设备覆盖选择顺序、不可变字典合并及基础层应用时的 `_Exclude` 删除语义，保留各层来源记录，见[454记录](migration/ios18e/services454-native-device-carrier-overlays.md)、[455记录](migration/ios18e/services455-native-carrier-exclusion-composition.md)；已通过原生目录成功状态区分实际无匹配与读取失败，见[456记录](migration/ios18e/services456-native-carrier-matching-absence.md)。已接入同一次真实 UIM 输入的 MVNO 过滤、评分和覆盖合并，并删除重复异步别名读取路径，见[457记录](migration/ios18e/services457-native-mvno-carrier-layer.md)；真实 DMS 设备能力读取已接入独立服务生命周期，见[458记录](migration/ios18e/services458-native-modem-capabilities.md)。原生私有 RAT 查询现已接入真实 NAS 驻网观察及原始安全响应，见[459记录](migration/ios18e/services459-native-serving-radio-interface.md)；真实通话结束原因及原生 CSI 错误已接入实际通话生命周期，见[460记录](migration/ios18e/services460-native-voice-end-reasons.md)；原生原因码事件及公开订阅已接入真实结束通话和现有权限／生命周期链，见[461记录](migration/ios18e/services461-native-call-cause-events.md)；明确 QMI 拒绝的原生控制失败事件已接入，并补齐真实通话／无通话两个原始分支，见[462记录](migration/ios18e/services462-native-call-control-failures.md)；负回复体校验、普通拨号 CSI 分类及有来源的原生错误分组已接入，见[463记录](migration/ios18e/services463-native-command-failure-classification.md)；保持／恢复／交换请求已接入真实通话集合和 modem 操作，ACK 与实际效果分别记录，见[464记录](migration/ios18e/services464-native-held-call-operations.md)；普通接听现已按真实来电／等待通话集合选择原生操作，并分开保存 ACK 与实际接听效果，见[465记录](migration/ios18e/services465-native-waiting-call-answer.md)；原生会议合并请求已接入真实 active／held 集合，分别使用 CS／IP 命令及实际状态证据，见[466记录](migration/ios18e/services466-native-conference-join.md)；已区分无 UUID／无来源的原生 EndAll 与其他结束策略，并接入完整真实集合和独立命令效果，见[467记录](migration/ios18e/services467-native-explicit-end-all.md)；UIM 现已保留真实应用记录和四个配置索引，并将其绑定至载波身份读取的生命周期，见[468记录](migration/ios18e/services468-native-uim-application-context.md)；普通 GW 多模覆盖已按原始身份、评分、合并及键删除规则接入同一资源链，真实 1x 配对及父级启用条件仍待接入，见[469记录](migration/ios18e/services469-native-ordinary-multimode-layer.md)；已补接实际配置的 1x 身份文件读取及原系统导出解码接口，保留真实编程状态和读取前后证据，见[470记录](migration/ios18e/services470-native-provisioned-1x-file-source.md)；同卡主 1x／GW 的真实身份已接入私有载波采集和多模输入，未编程、未分配及错误保持区分，见[471记录](migration/ios18e/services471-native-same-card-1x-gw-carrier-input.md)；GSMA 的基础布尔条件和真实 PersonalWallet 开关已通过原生 CFPreferences 接入，缺失开关继续等待实际 APN／MMS 默认策略，见[472记录](migration/ios18e/services472-native-gsma-wallet-policy-input.md)；用户 APN 已按原始 CurrentHost 范围分别读取当前 ICCID 条目和旧版输入，保留空值与有效策略之间的区别，见[473记录](migration/ios18e/services473-native-user-apn-preference-input.md)；MMS 的 mobile 用户读取已实现原生 MobileHelper 客户端，使用实际 check-in、嵌套回复及有界生命周期，见[474记录](migration/ios18e/services474-native-mobile-mms-helper-client.md)；真实 MobileHelper MMS 输入已接入载波链，仅在开关缺失的默认分支使用实际非空 MMS 设置阻止 GSMA，见[475记录](migration/ios18e/services475-native-mobile-mms-carrier-consumer.md)；已按原生 SimSlot 接入旧版 Attach APN 和只读合并，在有实际依据时判定 UI APN 默认输入，并修正偏好读取的最早时间戳，见[476记录](migration/ios18e/services476-native-ui-attach-apn-default-input.md)；UI APN 已补入实际用途掩码和原生来源分支，在有证据时确定条目保留／丢弃并用于默认输入，未观察到的运营商条件继续保持未知，见[477记录](migration/ios18e/services477-native-ui-apn-purpose-observations.md)；当前按注入项集中处理 `libpong-ims18`，已补入真实 MCC 的 GSMA 区域路由并逐类核对旧钩子及清除条件，见[478记录](migration/ios18e/services478-native-gsma-routing-and-ims-item-audit.md)；已核对原生六字段通话能力来源，将真实 IMS 语音观察用于原生注册回复，并补上 UIM 应用一致性核对，见[479记录](migration/ios18e/services479-native-call-capability-voice-source.md)；真实 CS 附着已进入 NAS 生命周期，并与 IMS 语音及原生设备策略组成保留未知值的私有通话可用性观察，见[480记录](migration/ios18e/services480-native-circuit-call-availability-source.md)；紧急 Wi‑Fi 的原生策略已按独立来源和未知值组合，且核对并修正数据分支为“上下文已配置”，来源提供者仍待接入，见[481记录](migration/ios18e/services481-native-emergency-calling-policy.md)；已接入原生默认路径的 Wi‑Fi 观察器及控制器生命周期，并核对纠正相邻网络可达性分支，见[482记录](migration/ios18e/services482-native-calling-wifi-path-source.md)；OtherKnown GSMA 资源已接入实际命名候选、签名、MCC 区域与同卡 SIM 配置读取，来源与最终应用权限保持区分，见[483记录](migration/ios18e/services483-native-other-known-gsma-resource.md)；普通运营商与条件 GSMA 资源已在同一 UIM／目录快照中读取并核对完整文件字节，见[484记录](migration/ios18e/services484-native-coherent-gsma-inputs.md)；旧式通话订阅已接入实际 RunningBoard 进程生命周期，挂起／退出即时撤销授权，见[485记录](migration/ios18e/services485-native-call-peer-lifetime.md)；现代 NSXPC 通知订阅现共用真实 audit token／RunningBoard 生命周期与独立初始期限，见[486记录](migration/ios18e/services486-native-nsxpc-peer-lifetime.md)；四个 TUCallCapabilities 类方法覆盖已移除，恢复原生客户端／sender identity 计算，当前剩余七个补丁源文件，见[487记录](migration/ios18e/services487-native-tu-consumer-restoration.md)；CoreTelephony／CSD 客户端覆盖及轮询已删除，共享 IMS 库仅向 CommCenter 加载，当前剩余五个补丁源文件，见[488记录](migration/ios18e/services488-native-ims-client-restoration.md)；原生六字段通话能力查询契约已接入，缺失真实策略来源时保持数据不足错误，见[489记录](migration/ios18e/services489-native-six-field-query-contract.md)；配套原生六字段变更通知已接入相同完整值构造器，来源不足时仍不发送模型，见[490记录](migration/ios18e/services490-native-capability-notification-contract.md)；WDS 已接入真实订阅绑定、profile 双读与前后列表／UIM 核对，存储配置与原生已配置上下文保持区分，见[491记录](migration/ios18e/services491-native-wds-profile-source.md)；WDS 读取结果现保留实际分配与双遍帧／UIM 证据，控制器在返回前重查当前卡及生命周期，见[492记录](migration/ios18e/services492-native-profile-consumer-evidence.md)；WDS 已接入显式授权的真实会话控制与连接／地址读回，命令接受、已观察效果和网络配置保持区分，见[493记录](migration/ios18e/services493-native-wds-network-lifecycle.md)；真实 WDS 已接原生 add-only 地址服务与自身撤销／内核地址观察，路由及 DNS 发布仍待迁移，见[494记录](migration/ios18e/services494-native-ip-address-consumer.md)；原生会话已补状态发布、读回及自身撤销，实际路由／解析器与完整服务接管尚未完成，见[495记录](migration/ios18e/services495-native-session-owned-ip-publication.md)；已移除该路径的原生库自动重试封装，改为固定 configd 会话和逐键撤销证据，见[496记录](migration/ios18e/services496-native-fixed-configd-session.md)；已接目标 XNU 路由快照与原生主服务结果的只读核对，实际 DNS／完整接管仍待完成，见[497记录](migration/ios18e/services497-native-kernel-route-observation.md)；已接原生 DNSConfiguration 实际输出的双回复读取与自身配置匹配，查询效果及完整接管仍待完成，见[498记录](migration/ios18e/services498-native-dns-output-consumer.md)；已补真实呼叫 UUID 上的 QMI 突发 DTMF 后端，原生按键音前端及完整服务接管仍待完成，见[499记录](migration/ios18e/services499-native-owned-burst-dtmf.md)；突发 DTMF 发送前已接实际 VOICE 命令支持查询，并保留查询后的新呼叫读取与写入检查，见[500记录](migration/ios18e/services500-native-voice-message-admission.md)；已补连续 DTMF 原生开始／停止及关闭前的自身所有权清理，原生前端与运行验证仍待完成，见[501记录](migration/ios18e/services501-native-continuous-dtmf-ownership.md)；已分离明确挂断与未决音清理结果，保留清理后的新呼叫读取及原有写入检查，见[502记录](migration/ios18e/services502-native-termination-after-tone-failure.md)；已将未提交证据移到实际 IOABP 写入前的拒绝点，区分授权检查与驱动提交，见[503记录](migration/ios18e/services503-native-qmi-prewrite-evidence.md)；已将真实来电号码的独立有效期接到原生列表与身份变化通知，最终发送再次核对来源，见[504记录](migration/ios18e/services504-native-call-number-evidence.md)；已接入同版 DTMF 属性协议与真实权限检查，见[505记录](migration/ios18e/services505-native-dtmf-property-interface.md)；逐层核对原生呼叫模型后，已删除作用域错误的全局 Type 读写，真实目标／队列策略不足时明确返回不支持，见[506审计](migration/ios18e/services506-native-dtmf-call-scope-audit.md)；已补入真实 Start 对端的有界授权租约、RunningBoard 初始回调与同连接 Stop 校验，原生发送仍待实际目标及队列策略，见[507记录](migration/ios18e/services507-native-dtmf-peer-authority.md)；Type 属性已按真实空集合后的明确模型创建接回每通呼叫的作用域，保留未知分支及最终回复时效核对，见[508记录](migration/ios18e/services508-native-call-scoped-dtmf-type.md)；已核对并接入原生 handler 的本地初始值、真实空模型分支及新上下文的单模型接纳，读取失败不会重建初始权限，见[509记录](migration/ios18e/services509-native-dtmf-handler-initial-state.md)；Type 已按模型创建顺序选择首个符合者，并补齐已知无选择分支，普通按键的真实委托与队列已定位，发送仍待策略与完成条件，见[510记录](migration/ios18e/services510-native-dtmf-ordered-selection.md)；原生 Start／Stop 已接入有明确依据的来电连续音分支，绑定真实对端与后端释放证明，其他模式和队列仍待完成，见[511记录](migration/ios18e/services511-native-incoming-continuous-dtmf.md)；默认 Type 0 已接入实际 3GPP 策略，LTE 独立后端扩展单独记录来源，未知恢复状态不再被重建默认值授权，见[512记录](migration/ios18e/services512-native-dtmf-type-zero-policy.md)；已分开设置校验与已提交音调的存续授权，修正 Type 赋值引发多余停止的问题，主叫漫游来源仍待完整原生策略，见[513记录](migration/ios18e/services513-native-dtmf-submission-and-lifetime.md)；完整事件与操作策略、多模／GSMA／全局层及完整原生消费者仍待迁移。
独立蜂窝服务已加入普通拨号、定向通话、VoLTE 配置和事件源码，本轮补齐从实际 SIM 读取归属运营商代码及原生查询，作为完整通话能力／运营商策略的输入，见[443记录](migration/ios18e/services443-native-subscriber-network-source.md)；剩余3条注入规则、8个含修改点的源码文件，完整通话／音频等迁移仍未完成，构建、安装与启动继续暂停。

## 驱动仓库

`drivers/` 下每个板级驱动都是独立仓库的 submodule（写法与 [UniXNU-sheng](https://github.com/UniXNU/UniXNU-sheng) 相同）。路径名保持不变，构建脚本与驱动之间的相对 `#include` 不必改。

| 路径 | 仓库 | 适配硬件 |
| --- | --- | --- |
| `drivers/ArmCpu` | [pong-arm-cpu](https://github.com/Chengdong-Yu/pong-arm-cpu) | SM8475 GICv3 + ARM generic timer，PSCI 从核启动；上游 [ArmCpu](https://github.com/UniXNU/ArmCpu) 的 Pong 变体 |
| `drivers/ArmDTPlatform` | [pong-arm-dt-platform](https://github.com/Chengdong-Yu/pong-arm-dt-platform) | Apple 格式设备树平台专家（`/chosen`/`/cpus`/`/arm-io`）；上游 [ArmDTPlatform](https://github.com/UniXNU/ArmDTPlatform) 的 Pong 变体 |
| `drivers/NativeRamBlock` | [pong-ram-block](https://github.com/Chengdong-Yu/pong-ram-block) | RAM 后端 Data 卷（sparse seed + 持久 overlay）；上游 [RamBlock](https://github.com/UniXNU/RamBlock) 的 Pong 变体 |
| `drivers/DarwinBoot24` | [pong-darwin-boot24](https://github.com/Chengdong-Yu/pong-darwin-boot24) | Darwin 24 UEFI XNU 加载器 + PONGFAT1；上游 [DarwinBoot](https://github.com/UniXNU/DarwinBoot) 的 Darwin 24 变体 |
| `drivers/AdrenoMetal` | [pong-adreno-metal](https://github.com/Chengdong-Yu/pong-adreno-metal) | Adreno Metal 前端（pin `c6d29ca`）；上游 [AdrenoMetal](https://github.com/UniXNU/AdrenoMetal) |
| `drivers/NativeUfs` | [pong-ufs](https://github.com/Chengdong-Yu/pong-ufs) | SM8475 UFS host（`0x01d84000`）、SID `0xe0`、SPI 265；SHNGROOT v1 三窗口 |
| `drivers/PongAdreno` | [pong-adreno](https://github.com/Chengdong-Yu/pong-adreno) | Adreno 730 GMU/CP/HFI/ZAP/SMMU/scanout（Cape GPUCC） |
| `drivers/PongMetal` | [pong-metal](https://github.com/Chengdong-Yu/pong-metal) | 原生22G100 的 A730 Metal 前端与 GOP 扫描输出 |
| `drivers/PongPower` | [pong-power](https://github.com/Chengdong-Yu/pong-power) | ADSP PAS1、TFA9873 双功放、WCD938x、NT37705 DCS 背光、电池 |
| `drivers/PongUsb` | [pong-usb](https://github.com/Chengdong-Yu/pong-usb) | SM8475 DWC3/eUSB2 + NXP repeater，32 KiB DMA / SID0 |
| `drivers/PongWifi` | [pong-wifi](https://github.com/Chengdong-Yu/pong-wifi) | QCA6490：PCIe0 + MHI + ath11k，SID `0x1c01` |
| `drivers/PongBootCapture` | [pong-boot-capture](https://github.com/Chengdong-Yu/pong-boot-capture) | PMK8350 SID0 SDAM7100 原生显式重启与 panic 后 REC |

| `drivers/PongBaseband` | [pong-baseband](https://github.com/Chengdong-Yu/pong-baseband) | X65、IPA5.1/GSI3.0、原生QMI/PDP与IMS控制 |
| `drivers/AppleKeyStoreState` | [pong-apple-keystore-state](https://github.com/Chengdong-Yu/pong-apple-keystore-state) | Darwin24原生KeyStore状态接口 |
| `drivers/SoftwareAES` | [pong-software-aes](https://github.com/Chengdong-Yu/pong-software-aes) | Darwin24原生软件AES组件 |

跨驱动头文件 `drivers/PongProbe.h` 仍留在本仓库。克隆时请加 `--recurse-submodules`，或之后执行 `git submodule update --init --recursive`。

## 构建

需要Python3.12、完整Xcode/iPhoneOS SDK、dtc、对应Apple公开源和匹配22G100的本地ABI、固件与存储布局。Apple二进制、Pong私有固件和NV不随仓库发布。

```sh
git clone --recurse-submodules https://github.com/Chengdong-Yu/UniXNU-pong.git
cd UniXNU-pong
python3.12 kits/PongPlatform24/prepare-native-ios18e.py --check
cp local.toml.example local.toml
```

在`local.toml`配置本地输入后，按[原生构建说明](kits/PongPlatform24/NATIVE_IOS18E.md)运行`build-pong-ios18e.py`，重新生成原生绑定和闭包，再用`build-pong-ios18e-boot.py`打包。配置校验或源码内核编译不能替代最终原生fileset绑定。

当前源码依赖检查由GitHub Actions执行；已移除仅适用于旧arm64系统的托管镜像打包流程。完整原生镜像需要本机提供匹配的私有输入，不能用旧缓存或占位身份生成可启动结果。

源码直接位于仓库根目录的 `scripts/`、`userland/`、`patches/` 与驱动子模块中；构建不再导出 `native-source` 副本。新的原生启动、物理输入与只读APFS路径见[302记录](migration/ios18e/services302-native-bootstrap-input-filesystem.md)。

当前 IMS 注入项新增真实 WMS 存储读取源码及独立绑定／退出所有权核对，见[514记录](migration/ios18e/services514-native-wms-storage-source.md)。尚无原生短信端点，旧 IMS 注入仍未退休；完整迁移和审计前不构建，安装／启动继续暂停。

同一 IMS 项已补接原生服务中心地址查询、真实 WMS 来源和逐层权限／旧时间戳核对，并修正重开时的并发所有权读取，见[515记录](migration/ios18e/services515-native-smsc-query.md)。完整短信与 IMS 退休仍未完成；构建、安装和启动继续暂停。

同一 IMS 项新增真实 WMS 服务状态读取及原生短信就绪策略核对；保留未知枚举，未将绑定／ACK 当作短信可用，见[516记录](migration/ios18e/services516-native-wms-service-state.md)。完整原生就绪、短信和 IMS 退休仍待完成；继续暂停构建、安装和启动。

同一 IMS 项已补齐 WDS 实际客户端释放回调与共享通道退出的次序，保留网络／mux 未释放的隔离状态，并核对载波参与短信编码选择，见[517记录](migration/ios18e/services517-native-wds-release-barrier.md)。完整迁移与旧库退休仍未完成；继续暂停构建、安装和启动。

同一 IMS 项已补接真实自有 WDS 句柄清理、迟到命令结果保留及精确未提交证明；实际断开／同卡核对后才继续释放客户端，见[518记录](migration/ios18e/services518-native-owned-wds-drain.md)。原生 IP 清理和完整服务接管仍待完成；继续暂停构建、安装和启动。

已按最新清除优先级删除剩余 IMS／通话进程注入源码、构建／加载／打包路径及其专用内核属性轮询，见[519记录](migration/ios18e/services519-retire-ims-process-injection.md)。启动所需 PAS／RFS／原生传输保留；完整蜂窝功能尚未完成。当前剩两条旧注入规则，下一项为 BBU／context／RFS；清除与审计后先合并上游，再干净安装、清空 Data 并启动。

已删除 BBU／context／RFS 进程钩子及其构建、加载、打包、策略标记；启动所需 RFS 就绪改为真实文件与原生 VFS 核对，见[520记录](migration/ios18e/services520-retire-bbu-context-rfs-injection.md)。当前仅剩 Preferences 图标旧注入，内核 activation 兼容模型及完整残留审计仍待处理；尚未构建或部署。

已删除最后的 Preferences 图标注入与通用内核进程插库入口，见[521记录](migration/ios18e/services521-retire-final-ui-and-exec-injection.md)。当前运行库注入规则／userland 补丁点均为零；原始代码页／launchd／AMFI／内核兼容模型的全量审计仍未完成，尚未构建或部署。实际 Metal Apple2 功能缺口保留为待实现。

进一步删除 AW／MCM 原始代码页改写、DT 指令表及通用内核文件页改写入口，见[522记录](migration/ios18e/services522-retire-native-code-page-rewrites.md)。launchd 仅保留现有原生启动任务的资源资格配置，并加强独立输出／区段边界约束。原生初始化行为与内核 activation／AMFI 模型仍需后续核对；尚未构建或部署。
