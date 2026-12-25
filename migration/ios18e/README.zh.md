# Pong iOS18.6.2 arm64e 迁移

目标是 iPhone17,2 / D94AP 的18.6.2（22G100）原生 restore。XNU源码为11417.140.69，CPU、内存、屏幕、触控、UFS、QCA6490、ADSP/TFA9873和A730仍使用Pong的真实资源。iPhone的T8140芯片标识仅用于选取restore，不能拿来配置SM8475硬件。

当前主机已完成完整DEVELOPMENT arm64e内核、600字节原生Metal设备接口、arm64e Turnip/Rust桥、Wi-Fi、UFS、AES、音频、电池、亮度、USB和用户态组件。完整内核使用`-Os`放入保留kext之前的连续可执行空间，保留断言、PAC和驱动。27个保留组件的原生导入绑定已闭合，启动镜像已构建；首次实际启动在launchd之前发生panic；REC日志已定位到fileset块映射拆分丢失相邻kext头部，以及早期空栈指针引发的PAC二次异常。修正与arm64e审阅见[本轮记录](services175-early-fileset-pac.md)，后续设备启动结果另记。

## 原生iPhone配置

系统模型为`iPhone17,2`，目标板`D94AP`，名称`iPhone 16 Pro Max`，软件监管型号`A3084`，软件销售型号`MYW33LL/A`。artwork subtype使用本版原始设备树的2868、scale3，软件内存性能等级为8，原生资源回退型号为`iPhone16,2`，启用原生大尺寸phone布局及arm64e应用架构。实际帧缓冲仍为Pong的1080×2412，CPU仍为8核，物理内存12GiB。容量和电池状态从真实Pong服务读取。

新目标的UI构建不链接旧Settings修补，音量默认值迁入独立`audio_volume18.c`；编译期固定原生phone并剔除不再可达的iPad代码。新系统不运行旧iPad转手机的MobileGestalt能力覆盖、状态栏工厂替换、壁纸catalog转换、输入法idiom转换、Safari缓存路径改写或Settings图标/About指令补丁。原生iPhone资源负责这些功能；容器路径、真实触控/亮度、USB与音频桥保留。旧22H374指令偏移和UUID不得仅换版本号后重新使用。

## 本地构建

1. 用`board.toml`固定的Customer Erase Install输入，准备原版OS、SystemOS、AppOS和kernelcache。Apple内容及高通固件不提交。
2. `derive-pong-fileset-parent.py`根据实际父类注册和全部PAC方法签名生成本版UFS、AES和GPU父类绑定。
3. `build-pong-ios18e.py --phase full --configuration DEVELOPMENT --chained --optimize-size`编译独立源码树。完整构建需要`--native-inputs`、`--kernelcache`、`--unixnu`、`--adreno-firmware`及`--volume-layout`。
4. 使用`map-pong-fileset18e.py`生成本版函数和数据绑定。不同镜像只可提供经过代码/ABI证据确认的名称，最终地址必须来自本次源码内核。保留真实pure-virtual失败处理，禁止以返回成功或通用stub补缺口。
5. `plan-pong-fileset18e.py`完成选中kext的全部分支、数据引用和链式指针闭包后，用独立的`build-pong-ios18e-boot.py`打包。它重新执行实际重定位，仍有缺口就只写报告，不输出镜像。分析报告中的`bootable=false`不是可刷镜像。
6. `prepare-ios18e.py`用同版三个系统卷生成服务清单并更新独立OS副本。Wi-Fi的完整Pong PWF2包放在`/pong/firmware/qca6490.pwf`，独立工作线程在根卷可用后按需读取；ADSP仍从`/pong/firmware/adsp.mbn`读取。

128GB Data、软件包数据库、USB配对和用户关闭锁屏音效的偏好保留。系统更换使用全新22G100文件系统，不能向22H374 APFS元数据直接应用跨版本band差量；之后同一文件系统更新继续只写修改部分。首次系统迁移使用`install-pong-ios18e-system.py`，仅写OS/SystemOS并最后提交4KiB窗口目录；不刷boot、不自动重启、不写Data。

原生目标只采用`patches/xnu-ios18e/series`明确列出的Darwin24板级修补。生成的构建覆盖目录不再扫描全部旧补丁；重复的独立CPU偏好补丁已删除，其实现已包含在基础修补中。原生init不会向InputUI、Safari、Preferences、PosterBoard、runningboardd注入旧iPad展示逻辑，旧壁纸数据库schema和poster身份替换亦不进入原生路径。机型缓存标记改为`iPhone17,2-22G100`，因此保留Data时仍会清除旧机型的两个MobileGestalt答案缓存，不覆盖用户偏好。

源码内核已有实际ADSP输出的IOAudio2Device类，原生集合根列表排除重复的Apple IOAudio2Family，避免同名元类在启动时重复注册。原版IOAudio2用户态仍保留，通过实际Pong服务调用。

## 加载器

DarwinBoot24同时接受原arm64 Mach-O和新的arm64e/fileset，只装入集合的根段一次，并检查`com.apple.kernel`入口。交接前检查PAC ISA；密钥访问及各核EL0/EL1认证仍须由实际启动记录确认。完整加载器与新集合必须配套，不得沿用只接受CPU subtype0和MH_EXECUTE的旧二进制。

## 发布状态

当前仅本地迁移，未创建或更新PR。用户授权后的22G100 OS/SystemOS写入已完成，128GB Data保持原位；配套内核启动另行记录，不能把卷写入完成当作新系统已开机。原workflow保留；新架构构建由独立入口和生成配方承载。

## 本轮清理与构建记录

- `compile_ui`按选中版本构建：22G100不链接`settings_compat18.c`，独立保留原生类别音量适配；编译期固定native-phone及dead-strip剔除旧iPad转换路径。实际arm64e UI编译成功，并已更新本地OS副本。
- 新profile使用`configs/ios.config`；board的内核/启动入口选择独立arm64e实现。菜单标题从当前board读取，不再写死旧Pro机型。
- artwork仍采用D94AP的2868和scale3。Pong显示链路目前声明sRGB，不能仅为了与Apple面板字段相同就公布未经接通的P3输出、Apple9 GPU特性、Apple电池或mav24硬件。Pong的1080×2412、SM8475/A730、QCA6490和ADSP资源保留。
- XNU布局在不重叠之外，还检查`__LAST`、`__LASTDATA_CONST`及`__PRELINK_DATA`语义；所有保留kext代码和可写数据必须落在实际XNU推导范围内。
- 本轮按实际源码语义、RPC消息ID、PAC方法/字段类型和同版数据引用复核，未解析项由113项降到0，完整集合已输出。源码未嵌入FIPS POST，只由保留的原版corecrypto组件提供，打包时分别处理实际存在的字段，不要求一个不存在的源码内核HMAC段。已写入配套OS/SystemOS，128GB Data保留，设备启动结果另记。
- 新版libIOABP和libPCITransport已从同版原生cache局部提取到本地，用于接下来的实际ABM ABI适配。基带公共源更新并编译到43d85fb；Pong PAS/QRTR/IPA仍未接通，蜂窝能力不能据此标记可用。

编译、布局和打包记录保存在PongDev的services174目录；本轮未执行测试、基准或镜像哈希/回读校验，未操作远程PR和workflow。

services175 实际已越过上述旧故障，加载原生加密、存储和平台依赖；之后在最终页权限收紧时触发连续提示一致性断言。services176 根据重叠范围调整初始 TEXT 页策略，保留断言与 PAC；完整版本兼容性复核及设备结果见[本轮记录](services176-fileset-final-permissions.md)。

services176实机已不再panic，8核与A730 CP/真实fence均启动；新停点是根卷UUID等待。services177恢复了原生IOStorage通用匹配、支持新GPT SystemOS，并加入打包缺项约束。编译和27组件导入闭合后已临时启动，设备挂载结果尚未确认，见[存储启动记录](services177-root-storage-personalities.md)。

- [services523：原系统保持原样与自有运行时](services523-stock-system-owned-runtime.md)：清除原版文件、任务缓存、资源和偏好种子修改，重写自有打包及原生启动边界；IMS 暂缓，尚未构建或启动。

- [services524：移除内核激活状态替代](services524-retire-kernel-activation-model.md)：不再把 PAS 就绪当作原生激活、开通或 SIM 接受，保留真实 UIM 控制及错误。

- [services525：原版 Cryptex 的真实挂载视图](services525-native-stock-cryptex-namespace.md)：通过内核只读 VFS 视图保留原链接，移除虚拟 root 所有权替代，不改原文件。

- [services526：收窄原生开发策略](services526-scoped-native-development-policy.md)：dyld 仅保留原生依赖路径许可，platform 分类绑定实际只读系统卷；尚未运行验证。

- [services527：移除软件基带下载端点](services527-retire-software-baseband-loader.md)：保留真实 QMUX/PAS，移除未执行固件却报告下载成功的路径。

- [services528：匹配新 Data 的干净安装边界](services528-clean-native-data-install-contract.md)：要求实际新 UUID 和对应内核，整写三卷并最后提交目录；尚未执行。

- [services529：原系统源码清理审计](services529-original-system-source-audit.md)：原文件修改路径清理与真实启动边界源码核对已完成；下一步先合并上游，旧设备系统尚未更新。

- [services530：原版下层 OS 与原生上层运行时](services530-stock-lower-os-native-upper-payload.md)：保持原版 OS 不变；自有组件已构建，新的实际 Data UUID 已取得，整机安装与启动尚未执行。
