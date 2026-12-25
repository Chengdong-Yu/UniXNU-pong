# services198：干净 Data 与主线程诊断绘图修复

197 换壁纸后，状态栏、手势、电源键和音量键同时失去响应。REC 中没有本轮 kernel panic；物理电源/音量 HID 报告仍持续成功，GPU 提交/完成计数继续推进。35 秒时 SpringBoard 主线程在正常 runloop，180 秒时卡在 `CHSChronoServicesConnection::_subscribeToExtensions` 的同步 BSXPC 请求。

本地 `native_ui_observer18.m` 在 60/170 秒于 SpringBoard 主队列调用 `drawViewHierarchyInRect:` 绘制所有窗口，诊断截图会触发小组件的同步内容订阅。移除所有窗口绘图、图像编码和文件输出；只读取有界的窗口元数据，不访问视图内容、生成 widget snapshot 或占用实际 GPU 呈现路径。保留原生壁纸、状态栏 provider、手势和 HID 处理，不伪造 XPC 回复或 GPU fence。

用户明确授权清空独立 iOS Data。仅归零窗口 offset=42949672960、bytes=128000000000，再写入干净 APFS 模板，保留原 UUID `952D79E9-0CD4-47B2-B817-22889BF8AC50`。OS、SystemOS、安卓其他分区与物理 boot 分区不清空。模板保留用户关闭锁屏音效的设置，其余旧 LS/MI 下载占位、Poster 数据库和偏好不带回。

197 已内置的 41 个完整、同版签名应用及总计 229 项原生目录继续保留。mobile 原生应用登记工作进程在初次 LS 数据库尚未就绪时最多重试四次，间隔 15 秒；仍核对真实 executable、URL 与 installed/placeholder/demoted 状态，不伪造安装成功。

复用 197 已编译的 arm64e 内核（32 页 pmap teardown、真实迟到 scanout completion 处理均保留），重新构建 198 启动容器；本次只有用户态修复。系统更新按 REC 中当前 OS 为基线，只写 4 个变化 band、32 MiB。没有镜像哈希、回读比较、测试、benchmark 或 PR。

仅 panic 自动回 REC；普通重启 timer 关闭。设备结果在实际启动采集后追加，Fastboot OKAY 不等于壁纸交互已验证。

198 实机：Fastboot Sending2.696s/Booting10.180s成功。干净 Data 的原生应用核对为 `valid=229 repaired=0 pending_native_install=0 refused=0`，登记任务正常退出0；不再是197的41项占位拒绝。GPU scanout真实完成。首启尚未进入主界面，CloudTabsMigrator再次因SafariCore直接调用sandbox_extension_consume(NULL)反复SIGSEGV；容器库确实已加载，说明原dyld interpose未覆盖共享缓存内直连调用。198不能记为可用桌面；199针对实际入口补齐调用边界，不再清Data。
