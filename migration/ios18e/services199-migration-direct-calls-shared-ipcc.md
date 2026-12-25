# services199：迁移直接调用与共享 IPCC

## 198 真实崩溃与修复

清空 Data 后 229 项原生完整应用登记成功。首启 CloudTabsMigrator 反复 SIGSEGV，22G100 IPS 仍是 SafariCore → sandbox_extension_consume(NULL) → strcmp。已加载 libpong-container18，排除“库未部署”；共享缓存原生调用直达入口，dyld interpose 未覆盖该路径。

只对精确 22G100 sandbox/containermanager UUID、可执行范围、四条位置无关 PAC 序言匹配的入口设置每进程 COW 跳转。原生有效参数继续执行保存的 PAC 正确原函数；空 token 返回 EINVAL，不伪造成功消费。MCM 原查询与目录身份不变，只有真实存在、属于当前调用者的 Data 容器才申请实际内核 file lease。版本/序言不匹配不修改入口。保留 198 的轻量窗口元数据与完整应用登记，并正确接受 native-apps.count=0 的内置应用策略。

## 按官方基带指南推进共享传输

参考 <https://unixnu.com/zh/porting/baseband>。SM8475 的 LPASS、AOP 与 MPSS 共用 IPCC 0x0ed18000/GIC261；原 ADSP IRQ 读清所有 ID，却只处理 LPASS/AOP，后续 modem 会丢通知。

共享 PongPlatformResources 只附加一次接收中断，按(client,signal)分发到固定、boot-lifetime owner。callback/context 发布后才 enable；IRQ 仅确认实际通知并 wake，不分配、不阻塞、不解析 GLINK。保留原音频事件位及工作线程。PongModemDoorbell 将真实 client2 signal0/2 与同一接收端接线，需在 MPSS reset 前注册以保留 ready 边沿，部分注册可由同一 owner 重试，发送返回真实硬件就绪状态。

199 编译归档含新的 modem doorbell；新内核使用共享接收端处理既有 ADSP/AOP。MPSS PAS4/cx/mss 投票、SMEM 私有分区 owner、厂内 rmtfs、IPA5.1/GSI 和 ABM 仍未运行，不注册假的在线 modem、不复制 Coachz IPA4.2 或 iOS17 指令偏移。NV/EFS 不写入，原生电话/蜂窝组件保留。

## 部署约束

保持 198 干净的 128GB Data，不再次擦除。原生 arm64e 内核、22G100容器库/staticinit与基带准备归档编译完成；内核闭包和设备结果另行记录。只写系统改变的 band。仅 panic 自动 REC，无普通定时重启；不提交PR/push，不运行镜像哈希、回读比较、测试或benchmark。

主机结果：新 arm64e DEVELOPMENT 内核与源驱动编译完成，27 项原生组件链接闭包为0未解析。当前 OS 只修改4个band/32MiB，写入完成；Data/SystemOS未再次改写。device结果待串口采集。

199实机：Fastboot Sending2.682s/Booting10.176s成功。容器与consume的精确原生入口均实际命中；CloudTabs相关迁移worker正常退出0，没有再捕获原NULL-token SIGSEGV。SpringBoard发出native home/wake，60/170秒主队列元数据均完整返回，桌面/壁纸/状态栏窗口可见，语言zh_CN/zh-Hans-CN与Asia/Singapore正确。共享接收端版本中真实nativeIOAudio2 StartIO成功、stereo PCM输出启动。音频可听性及换壁纸交互未自动推断为验收通过。

另一个保留问题：SystemAppMigrator又将39项完整OS应用的记录指向Data中的`CFBundleExecutable=Executable`空包，原生登记为190有效/39拒绝。200仅退役与真实完整builtin冲突的无主程序包、用原生LS移除失效URL并重登记；不把这39项拒绝记录标成安装成功，不再清空整个Data。
