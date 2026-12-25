# 原生根卷等待：通用存储匹配与 SystemOS 格式

services176 不再 panic。REC 日志确认 BSD、原生 APFS2332.140.13、8核 first boot、A730 CP 初始化/真实 fence 和 IOAcceleratorES 发布已完成。根卷仍在等待 `D40FC672-4112-4A92-9C28-F85A0FAC3BFB`，反复出现 `rootvnode is not set`，尚未执行launchd。

## 已定位的两处缺失

1. 集合重建只为显式roots保留IOKitPersonalities。IOStorageFamily作为APFS的依赖虽然代码已加载，IOBlockStorageDriver、IOGUIDPartitionScheme、IOMediaBSDClient等通用适配器的字典却被去掉。PongUfsBlock已发布真实窗口设备，但没有驱动继续创建IOMedia、分区与BSD设备。新目标将IOStorageFamily明确列为root。其五个原生匹配字典均是Generic/IOMedia块设备适配器，没有Apple控制器MMIO；AppleARMPlatform/PMGR等硬件personality仍剔除。
2. 新SystemOS.cdr是真实GPT分区磁盘：其512字节处有EFI PART，首4KiB不是NXSB。旧窗口默认把SystemOS固定成raw APFS，因此日志明确拒绝发布。UFS现在按实际头部识别每个已声明窗口的GPT或4KiB raw APFS，并检查raw APFS非零block count不超过窗口。OS、SystemOS和Data的真实几何、写入范围及SID/同步策略不变。

启动打包器新增必要存储匹配项的构建约束：IOBlockStorageDriver、IOGUIDPartitionScheme、IOMediaBSDClient的实际IOClass/IOProviderClass必须存在，否则停止生成候选。它没有生成假介质或跳过真实文件系统探测。该变更可防止今后的依赖裁剪再次产生“代码链接完整但根卷不存在”的镜像。

## 其余配置复核

IOSurface的Apple依赖代码与Pong自有IOCoreSurfaceRoot使用方式维持，未把所有依赖personality一律恢复；Apple平台、PMGR及硬件watchdog仍不会匹配Pong。ADSP在stage2等待根卷读取实际firmware是当前根卷缺失的后果，不是已确认的独立DSP故障。Wi-Fi同样需要根卷中的Pong固件，不能先用Sheng或Apple固件代替。

八个核的ISAR1均为10011101211052，SCTLR为fc54799d/fc54793d；它们已执行带PAC的源码线程路径，不再只有ISA静态证据。EL0、原生IOAudio2、USB及UI服务仍须根卷挂载后确认。

本轮只更新内核和集合配置，不重新写系统卷，不动128GB Data与用户偏好，不开PR、不修改workflow。后续设备结果单独记录。

构建配置另外核对了三个UUID：实际编译源码内核含新OS的D40FC672及新SystemOS的6A42E17F，旧iPad的B07DF049/D96FCEC3均不在该内核。共享prepare报告保留旧默认值，但原生full入口已按volume-layout覆盖环境，未影响实际产物；原生最终build-result新增记录有效UUID，避免将共享prepare默认值误当成实际链接配置。

## 构建与部署

完整DEVELOPMENT arm64e内核编译成功；重新派生的27组件导入闭合，未解析项0。镜像打包确认三个必要的真实存储personality存在。services177已通过Fastboot临时启动，Sending2.716s、Booting10.077s均OKAY。OS/SystemOS本轮未写入，Data保持原位；设备根卷和launchd结果仍需实际启动记录确认，自动重启保持关闭。

## services177 实际结果

OS、SystemOS与128GB Data均已实际挂载，根UUID等待和SystemOS误拒绝均消失。APFS在加载/pong/init代码页时返回EINVAL，导致用户态未开始。ADSP/TFA9873与QCA6490均已完成实际初始化。新的页参数导入问题及修复见services178记录。
