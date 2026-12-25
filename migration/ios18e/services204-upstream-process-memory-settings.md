# services204：上游同步、设置 GPU 故障与独立应用内存

203 的真实故障发生在 Preferences 启动期间：A730 SMMU FSR=0x80000402，FAR 与 IB2=0x08605000，IB1=0x2b8b3000，随后全部前端报 DeviceLost。CPU、USB 和 launchd 仍运行，不能将它归因于设置服务未启动。故障记录在 PongDev 的 services203 USB 日志和 services204/previous-pstore。

## 上游

UniXNU main 13e5973748a8447cbb90520c9a2dd5e65e272435 已正常合并进本地分支，合并提交9e24a678543fc36f42908b163b033ace285cf87d。PongPlatform24、两个本地 OS profile 和其他本地组件改动保留，components.toml 冲突已完整解决。Adreno740=6fa7bae、AdrenoMetal=6416a76、GopFramebuffer=e47c1b8；QcomBaseband 子模块和独立编译源均为dd0199cf3300764ed52b23f4a47761f91fab21a2，与远程 main 相同，无虚构的新基带提交。设备仓库的 workflow 未改，未创建或更新 PR。

## GPU 与按应用内存

去掉旧的按 slot 固定分片。每个独立页表的用户范围均为0x20000000..0x100000000（3584MiB VA），实际物理 BO 随应用按需分配。保留 A730 ABI1 的32位地址、原生4KiB和实际页表隔离，不复制 A740 抢占或36/48位指令。

源码审计发现 CPU TTBR 切换前只等待提交 fence/GX idle，缓存清理放在新客户端的 prologue。它没有在旧页表仍安装时执行完整 LRZ/UCHE 清理。新增真实 CP drain 包和独立 timestamp，等待其完成以及 ring/GX idle 后才写 TTBR；失败保留 DMA 所有权并停止 GPU，不伪造 fence、不清除真实 fault。该操作有界，仅发生于实际页表切换。空的枚举连接关闭时不再强行把正在使用的其他客户端切换到内核页表。故障才记录实际 TTBR，帮助区分命令引用错误与页表状态。

该交接缺口是实际代码修复，但尚不能仅凭源码断定它解释了203的全部 nested-IB 故障，必须用新设备日志确认。

## 基带

203 PAS4 在无条件 PAS_SHUTDOWN 时返回真实 TZ -0x300048。REC 原生 remoteproc 显示 mss offline。对齐 Qualcomm remoteproc 的冷启动流程：不对尚未启动的会话强制 shutdown；先取得真实 PAS_INIT_IMAGE 成功，再初始化 APPS FIFO。若已有 foreign ready 状态则拒绝重置，不把 shutdown 错误当成功。后续 MEM_SETUP、实际固件装载、AUTH_AND_RESET、fresh SMP2P/GLINK/QRTR 判定均保留。MPSS/rmtfs/IPA5.1/ABM 没有被假标为工作。

## 主机结果

DEVELOPMENT/arm64e/22G100 源内核编译成功；27组件闭包全部绑定，未解析引用为0。此次仅内核更新，复用203系统和Data，不写系统旧APFS元数据、不运行镜像校验或性能基准。真实启动及硬件结果在采集完成后追加。

## 实机结果

204 Fastboot Sending2.726s/Booting10.179s成功。四轮45秒实际CDC未再捕获203同类CP/SMMU fault或DeviceLost，独立客户端实际使用3584MiB VA，60/170秒UI主队列元数据完成。MPSS通过PAS认证、装载约305MiB真实内存段、freshready和GLINK，短暂公布真实QRTR66/43服务，随后watchdog报DOG stalled initialization并退出。不能将早期ready当作持续可用的基带。WeatherPoster当前因VFX把NSObject函数常量字典强制桥接为MTLFunctionConstant而SIGABRT，205进行原生类身份修复。进入REC是为205必要系统增量安装，不设置任何定时重启。
