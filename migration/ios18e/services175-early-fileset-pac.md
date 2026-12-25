# 22G100 首次启动的 fileset / PAC 故障

services174 已实际写入原生 iPhone17,2 的 OS/SystemOS，但第一次临时启动在 launchd 之前 panic。27 个组件导入绑定闭合只证明链接完成，不证明运行正确。

## 日志与根因

REC 保存的真实日志显示：VM bootstrap 完成后，`kalloc_type_view_parse` 遍历 BootKC 的 Mach-O 入口。访问 AppleEffaceableStorage 头部 `0xfffffff00732ac30` 的 `ncmds` 字段时，FAR 为 `0xfffffff00732ac40`。LR `0xfffffff0089a447c` 位于该扫描函数。

集合 PRELINK_TEXT 包含这一头部。初始映射把 `0xfffffff007200000–0xfffffff007400000` 映成 2MiB 块。重定位后的源码 TEXT 位于 `0xfffffff007138000–0xfffffff0072e4000`；细化它的只读权限时，原 `arm_vm_page_granular_helper` 以空 L3 表替代既有 L2 块，只重建本次请求内的页，因而丢失其后的 kext 头部映射。这是新 fileset 非连续布局与旧引导映射假设之间的冲突。

源码修补在非 live 的 L2 块拆分时，先按真实旧 PA 和权限展开全部页，再仅修改本次请求范围。保留 AF、AP、内存类型、共享和执行权限，移除不适用于分拆页的块 contiguous hint。空映射仍从零开始，已有 L3 表照旧复用。未将空白地址伪装成内存，也未放宽整块权限。

## 被掩盖的异常

日志中最后的 PC `0xfffffff0082f504c` 是异常入口的 `autda`，ESR `0x72000002`；这是处理上述访问异常时的第二次异常。早期 `init_thread.machine.kstackptr` 仍为零，线程实际在 CPU interrupt stack 上运行；对这个空哨兵进行认证会失败。

修补仅让空 kstackptr 直接进入已有的 interrupt-stack 范围检查。所有非空栈指针仍执行原 PAC 认证；范围检查和真实 panic 路径均保留。

## arm64e 审阅

| 项目 | 当前结论 |
| --- | --- |
| PAC 密钥 | 启动路径在打开 MMU/PAC 前写入 IA/IB/DA/DB/GA 五组寄存器，后续 CPU/恢复路径加载同一启动密钥。首次 CPU 已执行带认证的源码内核；各核及 EL0 仍需继续启动记录确认。 |
| user JOP key helpers | 原生共享密钥配置不切换 Apple 虚拟化 diversifier；`ARM64_PROLOG` 在本版仅是 BTI landing 标记，不压栈或签名 LR，所以现有 leaf `ret` 不缺栈恢复。 |
| chained fixups | 由本机 XNU 早期集合加载过程签名；重新生成源码地址绑定，不沿用旧 iPad 地址或离线 PAC 值。 |
| 原版 kext | 使用 22G100 的实际父类、PAC 方法签名和显式导入绑定；移除了与 Pong 定义冲突的 IOAudio2Family。尚未到达 kext 启动阶段，不能据导入闭合宣称 ABI 全部实机合格。 |
| 非 Apple 硬件 | 保留 SM8475/GIC/PSCI、4KiB 页面及 Pong 驱动，不启用 SPTM、Apple IPI 寄存器或 T8140 MMIO。 |
| 用户态 | 22G100 原生 arm64e 组件，旧 iPad 指令偏移和展示转换未进入新路径。launchd 尚未到达，不能标记已启动。 |

修补由原生目标显式 series 选入，未更改旧 iPadOS 目标、远程脚本或 workflow。OS/SystemOS 已安装，本轮内核修补不需要重传系统分区；128GB Data 与用户偏好保留。编译和临时启动结果另行记录。

## services175 实际启动结果

Fastboot Sending2.712s / Booting10.175s 均成功。设备已越过旧 kalloc 扫描和空栈认证故障，加载了 corecrypto、pthread、Compression、CoreTrust、IOCryptoAcceleratorFamily、AppleImage4、IOStorageFamily 及原生平台依赖。新的 panic 是 `arm_vm_init.c` 活跃页映射 contiguous-hint 一致性断言，发生于 `arm_vm_prot_finalize`，launchd 尚未到达。完整证据保存在 PongDev 的 services175/panic-pstore。它证明早期故障已越过，不能据此宣称全部驱动或 EL0 PAC 已合格。
