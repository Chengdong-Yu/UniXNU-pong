# Mav24 首阶段先打开 Sahara 的握手顺序

## 实际226结果

226真实编译并临时启动，四段45秒USB捕获完成，主机通过已工作CDC请求同步重启，最终ADB明确枚举为recovery，pstore拉取成功。健康记录仍是BBUpdater98。日志表明native打开的首阶段通道是sahara而非pbl，native_boot_profile_queries=0、consumed_bytes=0、sahara_state=0。此前代码仅在PBL SendImage后向Sahara排HELLO，并在bootImageAccepted前拒绝Sahara写入，导致原生首阶段查询先打开Sahara时双方互相等待。

## 修复

只以实际MPSS PAS认证及ready/QRTR在线为握手前提，首次打开Sahara立即初始化有界协议状态并发送HELLO，允许先执行原生chip/serial command交互，不再强制PBL SendImage先于首次查询。状态转换只记录元数据，不打印身份、SIM或用户载荷。原生软件兼容图像交互仍不执行Apple固件；Pong真实固件和全部QMI/网络回复保留。

## 自动执行

227按用户要求构建、增量安装、临时启动，抓取4个45秒USB窗口后自动返回REC并读取pstore/原生健康日志。普通设备重启timer关闭，panic回REC保留。手机最终留REC；蜂窝开关、完整SIM/注册以及IPA5.1/GSI3.0数据面仍按实际设备结果继续推进，不能以Fastboot成功或HELLO排队代替联网验收。

## 固件namespace自动准备

为避免每个内核候选的bootmanifest变化都要求另一次OS目录更新，baseband-paths新增明确的PID1子进程模式--mount-preboot-view。它核对build、root及PPID1，读取当次实际/chosen属性，在root-owned Data目录建立仅含Mav24别名的只读bindfs union视图；挂载后检查既有arm64e cache与本轮Info.plist均可见，否则立即卸载自己的层。进程有5秒alarm，PID1另有7秒有界等待，失败仍保留原静态已准备路径；普通日志报告模式不变。没有计算镜像哈希，没有改动原始固件。后续纯内核试验无需因namespace改变而写OS，减少每轮传输与等待。
