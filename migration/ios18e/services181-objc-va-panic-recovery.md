# 原生ObjC地址位与panic返回REC

180首次实际进入原生launchd启动任务：hello、Bootstrapper7、Data初始化和persona/cache-loader任务均出现。新的真实panic是launchd_cache_loader作为关键进程SIGBUS退出；不是179原先的dyld默认身份问题。

仅读取该子进程core的Mach-O、线程和必要页。异常PC0x1989ae6c0读取x24+4，x24=0x4204acb0a8。前序指令从类元数据读出指针后执行AND0x7ffffffff8，保留低39位；真实地址应为0x204acb0a8，额外的bit38来自PAC。当前4KiB subpageL1配置T0SZ=26，只有38位用户地址空间，core note亦报告38。iPhone18原生ObjC的低39位指针ABI不能把bit38当作签名位。

仅native arm64e配置改为full4KiB L1（512项，4096字节），T0SZ/T1SZ=25、39位；标准pmap root分配、索引掩码、commpage和地址位报告跟随配置。仍是4KiB页和真实PAC，未修改Apple ObjC指令或去认证。普通arm64配置保持原subpage选择，内存物理容量与GPU32位IOVA不变。

用户纠正：180后的REC是用户手动进入，串口命令仅写出而无设备接受/重启证据，不能记录为USB重启成功。

新增panic-only返回：普通启动时映射Pong真实SPMI/IMEM复位窗口，验证控制器和restart-cell读取后发布回调。原生panic完整SavePanicInfo及诊断输出之后，回调使用有限轮询设置REC原因，写现有ramoops条目，等待5秒，再调用PSCI SYSTEM_RESET。panic上下文不分配、不锁registry、不访问文件系统、不启动工作线程。目标写入或复位失败会记录并回到原生panic终止流程，不能假称已REC。没有正常启动定时器，原始断言、panic和用户core仍保留。

默认native启动参数pong_panic_rec=1，可显式以0关闭。日志仍保存在REC原有/sys/fs/pstore读取路径，主机PongDev按候选版本保存。只有观察到USB断开后ADB recovery枚举并读到本轮boot标记，才记为自动返回成功。

参考：[UniXNU日志抓取](https://unixnu.com/porting/log-capture)；Apple公开objc4的class_data_bits_t/FAST_DATA_MASK定义与同版实际AND指令。
