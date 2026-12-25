# AW20036 活动页与原生基带控制器

## 用户反馈与证据

用户确认221蜂窝网络入口已出现；灯带未亮。221 REC实际chipID0x18且I²C全部ACK。AW20036_Driver_Qcom_v1.5.0原驱动的brightness_work在写显示页前先退出休眠。AWINIC V1.5芯片资料也明确休眠时page1..5不接收配置，退出休眠至少200us后才可写。上一版本把唤醒放在写入后，是具体初始化顺序错误。

## 灯带修复

保留Pong QUP0SE5、I²C3a、GPIO206/207及reset44，先SLPCR=0，等待1ms，确认SLEEP位清零，再用用户驱动的page4成对DIM/FADE布局。每段保留Nothing原厂电流平衡，fade128，使用本机原厂IMAX5；不复制驱动示例的非PongGPIO72/49，也不将所有die强制最大电流。最后读取实际SLPCR、GCCR、SIZE记录控制状态；DIM/FADE是只写SRAM，不伪造读回值。

## 基带修复

221已越过filter callback空对象崩溃，新崩溃为ApplePDPHelper callStructMethod的空this，同时BootController在TelephonyBasebandCreateController因缺少AppleBaseband触发原生assert。

仅针对实际22G100 ApplePDPHelper UUID，补充三类底层可选调用的空this检查，返回真实IOReturnNotReady；非空仍走原始PAC trampoline。新增原生AppleBaseband/AppleBasebandUserClient，查询实际PAS4供电及SMP2P ready；已供电时power-on为真实幂等完成，ABM manager/baseband软件状态按原生读取回写。需要真正硬件操作的reset、断电、SPMI不会空应答成功。控制器只随真实MPSS/QMUX transport发布，访问需实际基带entitlement或管理员权限，原生沙箱保留。

## 验收状态

主机编译与本轮设备结果分别记载。保留221用户确认的蜂窝入口、已接通的43-service MPSS、128GB Data、Wi-Fi、音频偏好及USB配对。完整ABM启动和IPA5.1/GSI3.0数据仍在接入；不把控制器出现当作SIM注册或可联网。

## 本轮实机结果

222 Sending/Booting均OKAY，四段45秒USB抓取完成，普通自动重启关闭且手机留在iOS运行。60秒和170秒SpringBoard均为16个窗口/8个可见；这不是人工目视画面验收。四段捕获范围未再出现此前CommCenter SIGSEGV/SIGABRT。

Mac实际MobileDevice配对验证和session均返回0；原生diagnostics_relay的IORegistry查询成功，读到AppleBasebandUserClient和`real integrated MPSS PAS4 owner`，确认新控制器实际注册。MPSS stage8/error0、43服务仍稳定，QMUX接口注册但opens/sent/received仍为0，ABM下一阶段和移动数据仍未接通。Glyph已按用户驱动与资料修正先唤醒再写显示页，本轮实际灯亮尚未得到用户确认，不能将寄存器ACK等同于可见效果。

用户后续确认222灯带可以正常亮起；保留该已验收的唤醒顺序、电流平衡和亮度，不随蜂窝接入改动。
