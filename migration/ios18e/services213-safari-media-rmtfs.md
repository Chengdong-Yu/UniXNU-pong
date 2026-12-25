# 22G100：Safari容器、软件解码与RMTFS实际错误

## 实际证据

REC里的两份原生MobileSafari崩溃记录停在`SFContentBlockerManager _createContentExtensionsDirectoryWithURL:`调用Foundation创建目录，发生于应用启动阶段。原生调用链为`_SFContentBlockerStoreURL`→`_SFSafariGroupContainerURL`→NSFileManager的`safari_mobileSafariGroupContainerDirectoryURL`，不应把这次SIGABRT当作GPU故障。

本版MobileSafari的实际application-groups包含`group.com.apple.safari`。修复仅在本进程有该权限、原生返回空值时，通过同版MCMSharedDataContainer恢复真实当前用户的AppGroup URL。原生函数继续追加它自己的内容拦截器路径；不编造UUID、sandbox token或跨用户目录，也不恢复曾导致挂起的全局dyld路径拦截。

212早期日志实际显示SSM transport up、IP0票据ACK，随后RMTFS OPEN返回INTERNAL，MPSS因`fs_device_efs_rmts.c:161 EFS: rmts_get_buffer api failed`退出。根因有两处：固件读取器只允许DSP/MPSS文件，拒绝四个已安装的原厂NV副本路径；NV副本为3MiB，而RMTFS一次读完整文件，超过读取器1MiB边界。

## 实现

- 固件读取器仅额外允许本机四个原厂NV副本路径，限制4MiB。RMTFS分块读取，每次最多1MiB；原厂分区仍不写入，后续写操作只作用于已有RAM shadow。
- 补取本机当前modem_b缺失的ipa_fws.b03/b04，组装原厂签名IPA5.1输入。使用DT保留的0x8b900000/64KiB及独立的metadata尾部8KiB，确认不与实际MPSS metadata重叠。IPA5.1对应GSI3.0；已启用的外部GSI管理器不能覆盖。
- 通过真正PAS15 INIT_IMAGE/MEM_SETUP/AUTH_AND_RESET加载；不假定GSI通道、IPA表、QMI INIT_COMPLETE或蜂窝联网已经完成。
- 原生AudioToolbox软件解码选择扩展到Safari/WebKit实际媒体进程。VideoToolbox传递软件解码规范，保留格式、回调、像素缓冲区条件及真实返回错误。使用当前系统缓存中的H264SW/AV1SW/ProResSW等实际解码实现，不宣称所有格式都可用。
- WebKit通过dlsym软链接VideoToolbox公共创建接口。对确切22G100 UUID及原生三指令veneer进行有限适配，重定位原始尾分支、保留PAC入口和紧随其后的函数；不改全局dlsym，不制造解码会话。
- exec规则配置由1024扩为2048，kernel、init、tweak-refresh一致，保留其他外设与FileProvider规则。
- 保留211的真实触摸IRQ和212的gate-free缓存排空/单环公平准入。

## 构建与设备

完整arm64e源内核和匹配Safari/媒体组件已编译。系统只写9个改动band（72MiB），Data128GiB、SystemOS、用户关闭锁屏音效的偏好不变。最终原生映射、Fastboot和设备日志结果单独追加。普通自动重启关闭，panic REC保留；不开PR或push。

## 213实际设备结果

Fastboot临时启动成功。Safari应用已越过原来的空AppGroup目录崩溃，但WebKit GPU随后在异步render encoder的纹理Arc克隆处重复SIGSEGV；不能据此宣称网页渲染正常。PAS15认证成功、SSM已打开并收到SysMon ACK，NV OPEN返回成功；ALLOC_BUFF因缺少640页低32位连续内存失败。这两项后续分别由214的独立render-pass资源快照和UEFI低地址lease修复。
