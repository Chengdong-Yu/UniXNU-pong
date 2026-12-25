# 22G100：上游GPU同步、128GB容量与原生蜂窝入口

## 上游同步

已获取UniXNU main、Sheng main、Adreno740/AdrenoMetal/QcomBaseband main，并补取此前指定的`fix/gpu-scheduling-and-metal`。main组件源码已处于最新；GPU分支尚有9个未合入的主仓库提交，已合并其`6b937d552bddc08bc55ef8d7a3cd45a34e3e6733`至本地core `f44459e3f2492a5f6e927568def91c14e87153a3`。

分支的组件pin比当前main组件旧。合并时保留较新Adreno740 `6fa7bae`、AdrenoMetal `e82788d`、GopFramebuffer `e47c1b8`，不倒退现有GPU实现。诊断、编译器输入列表和transient补丁冲突保留较新的main内容，PongPlatform24配置保留；stash保留且未push。现有Pong runtime已包含无固定byte上限的spare、room worker优先取spare、十秒老化与内存压力回收，也保留适配的transient GMEM及编码线程优先级；没有将A740专属MMIO/双环强行装入A730。

## 容量

系统卷现在9GiB，Data实际窗口为128000000000字节。NativeUfs直接发布64位`PongWindowBytes`，AboutDataSource的原生`Capacity`项使用Data窗口显示128GB；不把OS容量当作Data容量，不虚构可用空间。Gestalt的Data容量/剩余量继续取实际Data文件系统。

同一dyld cache内的直接调用会绕过普通interpose。对确切22G100 MobileGestalt UUID及已核对的copy/bool/int64入口作有限COW适配，原生未知问题经PAC-correct trampoline执行。copy公共入口只有8字节，使用页对齐自有入口的ADRP/BR，不覆盖紧随其后的PAC函数。范围、原指令不符合时保持原生路径。

## 蜂窝

实际DT中的Cape/X65、PAS4硬件节点允许TelephonyCapability为真，供原生Settings、ToneLibrary和CommCenter选择手机能力及移动网络入口。原生蜂窝launchd作业及Mach端点继续启用，noncellular重复作业禁用。SIM、NAS注册、激活、运营商、PDP和数据收发仍使用真实结果，未制造online或成功状态。

为仍未返回有效结果的NAS增加区分响应拒绝、格式错误和超时的持久状态。另读真实DMS operating mode与UIM卡错误码；同一端口所有并行QMI请求使用唯一transaction，未执行SIM/PIN写入、射频切换或NV修改。iOS ABM控制桥及IPA/GSI数据通路仍待接通，入口出现不等于联网完成。

## 铃声

216日志确认音量Ringtone=0.6886、ringer未静音，AAC软件decoder成功，因而不能继续只升音量。审计发现另一个样本所有权问题：DSP启动后清空HAL映射的环，并在启动后才取producer基线，会擦掉或忽略启动期间提交的短预览。

217只在设备首次发布前清环；StartIO在DSP转换前取producer基线，保留HAL已提交的数据。真实连续时钟、后续epoch判断、格式恢复、Q31转换、音量保护、StopIO尾音排空及五秒有界warm hold保留。216的78个ALAC16原生铃声和用户关闭锁屏音效的偏好不变。

## 构建与设备

完整arm64e源内核及配套UI、Gestalt、init重新构建，原生映射重新生成。保留现有Safari同步编码/原生采样兼容策略及其他外设、9GiB OS和128GB Data。仅安装改变的OS band，实机结果分别记录；不以构建成功代替页面、可听铃声或蜂窝验收，不开PR/push。
