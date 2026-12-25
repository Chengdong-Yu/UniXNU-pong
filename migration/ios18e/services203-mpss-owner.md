# Pong MPSS PAS4与QRTR硬件owner

目标：SM8475，iPhone17,2/22G100/Darwin24/arm64e。阅读UniXNU官方基带文档及QcomBaseband/Coachz分层说明，保持参考桥许可证与身份。公共桥最新仍为dd0199cf；未导入SC7180IPA4.2寄存器或iOS17二进制补丁。

## 实际输入与已知前提

REC原生mss remoteproc为offline，ADSP为running。原始PongDT规定MPSS PAS4、保留区0x8bc00000+0x13200000、SMP2P435/428、IPCC client2 signal0/2；IPA为5.1。本机活动slot_b固件已于2026-11-04从modem_b只读捕获，实际modem.mdt为ELF32，合并镜像约103MiB，32个program headers。Linux驱动uses_elf64能力标志不替代文件实际格式。

## 本轮实现

- 独立可选modem线程执行真实firmware读取、Pong保留区边界检查、PAS4 shutdown/init/mem_setup/auth-reset、SMEM分配、SMP2P及GLINK/QRTR处理，正常launchd不等待此线程。
- DarwinBoot独立分配64KiB低于4GiB的保留内存，传入/chosen/pong-modem-metadata；与音频/USB低DMA区互不重叠。该区只用于认证metadata，不承载NV或假成功状态。
- modem的AOP load_state请求在已有ADSP邮箱线程上执行；不建立第二个共享QMP owner。SMEM先本地互斥，再申请TCSR，避免APPS两个线程同时把owner id1当作排他锁。
- cx.lvl/mss.lvl等级384及xo.lvl3均查询原厂cmd-db后投票，不向共享供电发零值。固件按实际ELF段有界加载；保留PAS真实认证与错误。
- 0/1私有SMEM分区、428/435 SMP2P、478/479/480 GLINK均使用实际item；只有APPS写自己的FIFO索引。首次ready需要新门铃和实际远端ready位，不接受上次boot残留状态。
- QRTR实际服务发布/移除、收发及错误数量有有界日志，不记录SIM/APN消息内容。
- 完整App图标恢复、Metal参数编码和上版GPU资源修补保留；Data、系统语言、音频与锁屏音效偏好保留。

## 尚未接通

本轮不将板级线程等同于在线蜂窝接口。rmtfs/EFS数据服务、共享DMA授权、IPA5.1/GSI、Mav24对应22G100 ABM仍未上线，因此不发布没有实际后台的AppleBaseband，不返回假SIM/设备身份或移动数据成功。原厂FSG/FSC/modemst副本保持本地，不写回NV。

## 构建与设备结果

完整arm64e源码内核、DarwinBoot及公共QMUX桥归档已编译；新接口没有复用旧arm64e偏移。配套实际modem镜像仅存本机系统区。设备启动资格结果另补。按用户最新指示，本版启动后只读USB抓日志，不发手动重启命令；普通自动重启关闭，仅保留panic返回REC。


只读串口命令`modem status`（主机`pong-usb-command.py modem`）输出当前stage、最近PAS命令/返回、真实slave位、装载大小和QRTR数量。它不重新初始化、重启、访问NV或发QMI控制请求，用于遵循本轮启动后不手动重启的要求。


冷启动接口审计另外修复控制层的可选RX描述符约束：远端FIFO1尚未分配时，data/length为空，但head/tail必须来自已经存在的真实32字节描述符，GLINK初始化才可写APPS自己的rx.tail；不会把空描述符传给会解引用尾指针的初始化器。原厂Nothing SMP2P与GLINK源码也确认0/1私有分区、478/479/480及descs0..3的所有权。源码参考仅放本地PongDev/reference，不修改或发布固件。


## 主机构建和安装

最终完整arm64e源码内核编译成功，新native映射和27项组件闭包0未解析；DarwinBoot与QMUX准备归档均编译成功。系统使用刷新后的同一guest代际，只提交123个8MiB变更band（984MiB），Data和SystemOS保留。固件输入为107529384字节本机原厂modem镜像，没有把NV或Apple固件写到MPSS。临时启动使用`services203/boot-qualified/pong-xnu-initial.img`。后续USB只读结果另补，不设置普通重启定时器。


## 后续实际故障

203 串口只读状态显示stage=-4、SCMcmd=6、x0=-3145800（-0x300048），loadedKiB=0，QRTR services=0，MPSS未启动。另在打开设置期间发生真实GPU/SMMU fault：FAR/IB2=0x08605000，之后DeviceLost。原有mainqueue metadata不是GPU健康或界面完整可用的证明。204分别修复PAS冷启动顺序和旧页表缓存交接，仍需实际硬件结果。
