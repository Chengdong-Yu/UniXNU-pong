# 当前版本 USB 丢失：真实电源触发与共享 I²C 所有权

## 实际日志

228启动日志明确记录root transport已ready，UEFI交接stage2/status0/flags2（DMA已停、PHY没有保留认证），USB因此走本机eUSB2/NXP实际初始化。紧接着Pong资源记录RPMh response timeout; transaction retained，USB报real USB regulator/XO request rejected并永久退出初始化线程。后续真实PMIC已报告USB online1/VBUS约5V，证明不是假定没有插线；驱动已经退出，无法再枚举。

用户明确要求修当前版本、禁止回退。229沿用当前228源码、IMEI和蜂窝/维修修补，不启动旧226镜像，不回滚用户脚本/workflow。

## 修复

按NothingOSS原厂rpmh-rsc.c的__tcs_set_trigger硬件要求，先清TRIGGER并同步读回，再清ENABLE并同步读回，之后使能、触发。原版一次同时清除两位，可能丢失下一次触发。保留本机真实CMD_STATUS_ISSUED/COMPL、idle、实际编程address/data/command-enable，以及完成事件或进展核对；将进展状态保留到跨超时重试，绝不把旧的complete位直接当作本轮成功。超时槽有明确pending归属，后续调用先收回其实际完成，再处理新请求；不覆盖活动事务，不用假成功继续。

USB电源先完整解析真实cmd-db四路电源与XO，只有真实投票应答完成才访问未供电控制器/PHY。暂时未完成只等待可选USB worker，有60秒上限和重试；不阻塞正常启动、不伪造PMIC在线值、不降低已完成共享投票。Map重用检查物理地址、长度和缓存属性，避免重试泄漏映射。

USB的NXP repeater与已工作的AW20036 Glyph实际共用QUP0 SE5 I²C。新增独立共享总线锁，只覆盖各自真实GENI配置和传输，不与音频SE13或RPMh/SCM锁混用，防止延迟USB初始化与15秒Glyph点亮相互覆盖控制器寄存器。保留Pong电气值、电源顺序和灯带亮度。

## 验收目标

当前源编译、匹配原生绑定、只写变更OS bands后临时启动；确认电源/PHY就绪、真实CDC及Mux枚举、Mac原生配对/session、USB抓取，再自动回到可由ADB确认的REC并拉取pstore。不把Fastboot命令成功当USB已修复。Data128、工作Glyph/Wi-Fi/GPU/音频、已写的IMEI/维修修补都保留。

## 229 实机结果

最终源内核编译成功，27个原生组件闭包0未解析；只写7个OS bands、56MiB。Fastboot临时启动Sending/Booting均OKAY，未启动任何旧版镜像。

REC中的本轮pstore确认：真实电源/XO全部首轮完成，eUSB2/NXP revision=a2、ID=22:32:11，DWC3/SID0完成；Glyph也实际寄存器确认PASS。Mac配置为480Mbps、05ac:12a8、config1、SupportsIPhoneOS，CDC及Mux均可用。原生lockdownd QueryType回复正确，MobileDevice Connect、ValidatePairing、StartSession、diagnostics_relay收发均返回0，原配对保留。实际AppleBaseband属性包含真实15位IMEI，内容未写日志。

完成4轮45秒USB抓取后，串口REC命令返回0；ADB5037实际枚举recovery，pstore已拉取。不是仅按脚本意图推断已回REC。移动数据仍未接通：native Sahara读register4/96字节被旧桥拒绝、QMUX无收发，独立记录下一轮修复。
