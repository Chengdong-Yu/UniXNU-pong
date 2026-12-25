# 原生 iPhone ABM 接口与蜂窝检查路径

## 用户反馈与本轮证据

用户明确要求继续绕过蜂窝部件检查，并尝试让iOS把接口识别为原生iPhone基带。224实际pstore确认mobilerepaird中谓词swizzle已安装并实际调用，但用户仍看到提示；原生目录报告的MSU命名空间相对223发生变化，原先按旧日志准备的目录不能满足本轮启动。standalone路径仍空，不能把ADT一个属性或谓词swizzle当成完整验收。

## 软件接口配置

保留真实qcom,cape-modem-pas第一项、X65型号、PAS4/IPA5.1和实际高通固件，仅为22G100软件兼容层追加原版d94ap ADT的baseband,n41匹配名及/product baseband-chipset=mav24。实际原版DT来自本地对应IPSW，不使用旧版本寄存器/固件或固定苹果芯片序列号。CommCenter及只读路径helper的HasBaseband等五个原生typedGetter也对实际存在的Pongmodem开放；两者仍不改未知MG问题的公共入口，避免此前的递归/初始化回归。MG硬件model查询在这些软件消费者中对齐当前D94AP ABI，BasebandChipset表示mav24软件系列。

## 检查覆盖

增加实际存在的corerepaird消费者；准确CoreRepairCore UUID与isComponentFailed首两条指令匹配后，对该BOOL谓词同时补COW代码入口，以覆盖缓存内直接调用和早期IMP缓存。只改用户明确要求跳过的Apple部件故障判断，不改copyComponentStatus枚举、证书、校准、SIM或NAS/WDS回复。安装/加载情况在各进程私有Logs中有界记录，不靠静默假设。

## 与当前镜像匹配的固件命名空间

新的stage_preboot_view可直接读取待启动候选ADT的/chosen/boot-manifest-hash协议值，构造本轮对应的只读文件视图，不再复用旧日志里的命名空间。不做镜像哈希或回读校验；这只是读取启动链已经生成的协议属性。静态PID1仍挂载后检查arm64e缓存与目标Info.plist，失败则撤销这层视图。

## 真实状态

保留真实DMS固件版本、实际MPSS服务及原生控制器。本轮不伪造Apple硬件认证、SIM卡存在、运营商注册或联网。完整ABM引导、PBL/Sahara启动交互及IPA5.1/GSI3.0数据仍需继续接通。用户验收的Glyph、Data128、USB配对、Wi-Fi、GPU/音频偏好保留。主机/设备证据分开，最终设备留在运行中；不开PR不推送。

用户已确认225越过蜂窝部件检查，设置仍不能启用蜂窝网络。检查跳过视为此项已验收，不再改动；继续处理真实射频/CommCenter/QMUX链路。

REC后续确认：225实际standalone与personalized两条路径都成功读到原版Mav24/Info.plist，用户确认部件检查已越过。原生QMUX2已打开，但BBUpdater首阶段chipinfo读取缺口使其错误98重试；226继续实现明确的软件兼容启动交互，真实Pongmodem固件不变。
