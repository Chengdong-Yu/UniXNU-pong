# 原生 fileset 最终权限与版本接口复核

services175 的 REC 日志已越过首次 panic：kalloc 集合扫描完成，真实 corecrypto、AppleImage4、CoreTrust 和存储等保留组件开始加载。新故障发生在 `arm_vm_prot_finalize` 收紧 PRELINK_TEXT 权限时，仍未到达 launchd。

## 确定的映射冲突及修正

原生源码 TEXT 被安置在集合 PRELINK_TEXT 的空闲区内。初始映射为其中完整的64KiB页组设置 contiguous hint；最终 PRELINK_TEXT 的整体只读更新不设置 hint。XNU 正确拒绝在活跃翻译表中直接改变已有 hint，故在第1194行断言。原断言保持有效，不能删除它或仅屏蔽 panic。

新修补只在原生 fileset 的两个范围确实重叠时，禁止初始源码 TEXT 使用 contiguous hint。这样整个生命周期使用普通4KiB页，不会在最终保护阶段拆解活跃的 hinted group。真实 RO/NX、物理地址、AF、共享和内存类型维持，其他代码、数据和物理内存段仍沿用原优化策略。实际 XNU 有效页与连续提示断言均保留。

## 当前系统接口核对

- 新构建仍使用11417.140.69的DEVELOPMENT、完整驱动、arm64e编译、5组原生PAC密钥、4KiB页与同版22G100原版组件。没有使用T8140 MMIO、SPTM或Apple IPI来驱动SM8475。
- 集合扫描、原生MAC策略注册和多个保留kext已执行，PAC未被关闭。每个次级核及EL0仍未到达，不能以主核运行替代这些资格。
- 保留父类的168个IOAcceleratorES方法、IOAESAccelerator及UFS父类依据22G100实际PAC签名重新生成；新的源码链接会重新计算最终导入地址。
- 原生lockdownd的CESM可选硬件调用使用独立22G100指令序列与arm64e subtype检查；旧22H374地址不用于该二进制。
- 编译init/UI根据选中release选择arm64e/iPhone17,2；不链接旧Settings指令修补、不向Safari/PosterBoard/Preferences注入iPad展示转换。旧输入法、壁纸和状态栏处理没有仅替换版本号后复用。
- 音频时钟适配读取真实mach timebase，动态解析原生导出；只在已识别的24MHz getter形态及旧数值均匹配时请求修改。未知ABI保留原生值。构建记录原先写死22H374，已改为当前选中release和架构，避免把arm64e产物记录成旧构建。原生IOAudio2环/selector运行仍须到达audiomxd后确认。
- A730、QCA6490、ADSP、按键、USB、电池及亮度继续使用Pong资源。原版AppleImage4缺少Apple nonce/电源provider的日志不能据此伪造硬件成功。

本轮只更新内核与本地源码记录，不重新写OS/SystemOS、不清128GB Data、不更新PR或远程workflow。编译、打包与实际设备结果另列，不能把导入闭合或Fastboot成功当作进入系统。

## services176 设备结果

Fastboot Sending2.704s/Booting10.176s均成功。用户确认不再panic。REC实际日志显示已越过最终保护、BSD初始化，8个CPU均完成first boot并执行arm64e源码路径；SCTLR为fc54799d/fc54793d，地址和通用PAC特性存在。A730完成真实CP fence并发布IOAcceleratorES。仍未进入launchd：UFS已发布OS/Data块设备，但根APFS的UUID服务未出现，SystemOS因GPT被旧的raw-APFS检查拒绝。独立的EL0 PAC资格与应用启动仍未发生。后续修复见services177记录。
