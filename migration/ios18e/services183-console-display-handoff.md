# 首帧控制台交接与显示路径

182已经执行原生backboardd并提交首个显示图层。实际panic回溯为vc_enable → gc_enable → initialize_screen → PE_initialize_console → IOMobileFramebuffer::beginGraphics，返回地址在font-detach的ticket unlock之后。仅几十字节状态交换之前等待console writer滚屏，在等待期间持续关闭抢占，触发真实6.25ms临界区时限。

Pong显示模式控制使用可调度的try-lock重试。失败的try-lock恢复抢占，无锁等待100us后重试；拿锁之后仍只交换少量状态，读写互斥不变。早期和原本不可调度的调用保留原ticket接口。vcputc、真实panic处理及抢占超时断言保持。

同时修复关闭字体时释放旧font后继续发布已释放指针的问题：禁用后保持空font并重置olddepth，重新启用时实际重新分配。避免后续显示获取使用或再次释放旧font。

本轮仅更新kernel，继续使用182匹配22G100的600字节Metal ABI、原生PAC桥和背光空曲线初始化修复。Data/SystemOS和用户关闭锁屏音效的偏好保持。正常启动无自动重启；真实panic完成日志后才返回REC。

## 验证边界

源码按真实panic PC和指令定位。编译、临时启动及实际GPU/Metal提交、显示完成记录分别登记，不能用provider注册替代渲染完成。设备结果待记录。

## 实际183结果

arm64e DEVELOPMENT完整构建成功，27个native组件无未解析导入。Fastboot Sending2.712秒、Booting10.172秒实际OKAY。首帧控制台交接已越过，三段USB捕获未见该panic，原生backboardd/SpringBoard未重复退出，持续收到显示swap。120Hz swap/presenter节奏不能当GPU渲染帧率，GPU/Metal完成仍待资格确认。

按用户授权实际通过CDC发送reboot rec，设备返回accepted并同步文件系统，pmsg保存usb-recovery-sync、logs-committed-reset，随后真实ADB REC枚举，读取本轮完整pstore。

继续检查发现native准备只复制PongAdrenoMetal.bundle，没有复制插件明确依赖的PongAdrenoMetal.publish及PongAdrenoMetal.clients。REC实际OS两文件均ABSENT；插件的selectedClient按设计拒绝，此时没有Vulkan设备创建/用户GPU提交证据。下一轮补齐实际发布策略，仍保留CP、ABI和Vulkan独立资格门槛。
