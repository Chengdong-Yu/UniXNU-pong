# services197：完整系统应用、壁纸SDR与延迟scanout完成

## 实际196故障

REC的Data目录核对发现已注册39个系统可移除应用全部没有主可执行文件，属于restore占位包。仅有效LSproxy不等于完整安装。41个同版完整包（真实Mach-O及资源）仍保留在OS的native-staged-apps及本机原始固件中。

用户明确选择完整内置应用：将这些完整签名包移至`/Applications`，保留其原始identifier、签名、资源和扩展；停止旧可移除seed重复创建下载placeholder。mobile注册任务已带原生InstallForLaunchServices等所需entitlement，并检查实际可执行文件、isInstalled/isPlaceholder/isDemoted和URL。手机上的用户Data不清空，不改写虚假MI迁移成功或AppStore安装票据。此策略是用户要求的内置开发系统，会改变这些应用的可卸载行为。

196读取窗口未捕获新的kernel panic；真实GPUscanout在壁纸预览并行提交期间超过2秒，内核永久poison后拒绝后来完成，造成画面冻结。新实现将超时改成保留映射的待完成隔离，未知DMA仍禁止CPU写scanout；只有匹配sequence的实际GPU完成或明确未提交才解除隔离，真正失败/客户端关闭仍永久保留DMA保护。没有伪造fence或将超时当成功。

AegirPoster实际IPS反复在CAMetalLayer.setPixelFormat抛异常。当前22G100ClockKit初始化器的colorspace表实际为1→80、2→555、3→553（Apple私有EDR格式）。专用Aegir adapter选择该原生view的SDRcolorspace1，保持view自己的匹配texture/pipeline创建，符合Pong八位BGRA屏幕；其他Metal消费者和不明enum保持原样。

## 继续保留

196原生32页pmap回收小批次、此前内存窗口、独立GPU页表、USB/Finder配对、WiFi/亮度/HID和128GBData不回退。语言/时区实际日志保持zh-Hans-CN、zh_CN、Asia/Singapore。panic-onlyREC开启，普通timer关闭，主机不在正常guest运行时重启。

基带的真实GLINK/SMP2P/QRTR控制归档已编译；MPSS PAS4/电源、rmtfs与IPA5.1尚未上线。移动网络不能只用MG假开关替代真实modem。现有iPhone原生电话/蜂窝组件全部保留。

仅安装变更OSband；没有镜像hash、回读核对、测试、benchmark或PR。实际设备结果后续追加。

197主机阶段：完整41个同版签名包已内置，OS只改5bands/40MiB（复用本来已在OS的完整seed，未重复传全部程序）。新arm64e内核、runtime、27组件闭包构建成功。临时Sending2.714s/Booting10.171s均OKAY，主机仅采集，不发送REC命令。

197 实机补充：用户报告换壁纸后状态栏、手势及按键失去响应，41 项应用仍为旧 Data 占位；没有捕获本轮 kernel panic，HID 事件和 GPU 提交继续。主线程 180 秒栈为同步 ChronoServices 订阅，与本地诊断窗口绘图路径相符，198 删除该绘图并按新授权执行干净 Data 安装，不能将197登记结果记为成功。
