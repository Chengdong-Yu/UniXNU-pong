# NativeUfs

SM8475 UFS 主控制器传输层与 SMMU takeover：只发只读存储命令，为 XNU 提供根卷传输。

## 适配硬件

- SM8475 UFS host：`0x01d84000`、长度 `0x3000`，GCC UFS 页 `0x187000`
- SMMU stream ID `0xe0`，UFS 中断 SPI 265
- 根布局只接受 SHNGROOT v1，强制 OS / SystemOS / Data 三个窗口，块大小 512、flags 1

## 仓库关系

Pong 专属实现，上游没有对应组件（`UniXNU/ShengUfs` 是 SM8550 的另一套）。

## 说明

- `RootLayout.h` 决定只读根卷布局；`SmmuTakeover.h` 与 `PongPower`、`PongUsb`、`PongWifi` 共用。
- `NativeUfs.cpp`、`PongUfsTransport.cpp` include `../PongProbe.h`，该头由 UniXNU-pong 的 `drivers/` 提供，独立 clone 时缺失。

构建、接口与组件目录见 [UniXNU 组件目录](https://unixnu.com/reference/components)，板级输入与编译入口在 [UniXNU-pong](https://github.com/Chengdong-Yu/UniXNU-pong)。

## 实现细节

### 文件

- `NativeUfs.cpp`：`IOService` 前端。映射 GCC UFS 页与 host 寄存器窗口，取得 SMMU stream ID `0xe0`，注册 UFS 中断，然后交给传输层。
- `PongUfsTransport.cpp`：`pong_ufs_transport_start` 的板级实现，负责时钟、PHY 与设备初始化序列。
- `RootLayout.h`：userdata 里 SHNGROOT v1 的解析器，包含 LUN 0 GPT 与根镜像清单，强制 OS / SystemOS / Data 三窗口。
- `RootQueue.h`、`RootCommands.h`、`TransferPoll.h`、`RootTransportLayout.h`：队列接管、命令路径、单槽完成策略与 UCD/PRDT/DMA 布局；宿主故障注入工装复用同一份代码，只替换 MMIO 与同步原语。
- `RootDiagnostics.h`：被动快照格式化，不做任何信任或发布判断。
- `SmmuTakeover.h`：从 UEFI 接过 SMMU 的上下文编程，PongPower、PongUsb、PongWifi 共用。

macOS 27.3 的 SHNGROOT v2 路径为 OS、SystemOS 和 App 提供已验证的只读存储。启用持久 Data 时，写入只进入通过 GPT 和范围检查的独立窗口。Pong 和 Sheng 的写回路径都使用普通 `WRITE(10)` 写入数据，再用 `SYNCHRONIZE CACHE(10)` 保证数据落盘后提交位图。显式写穿和覆盖层初始化仍使用 `WRITE(10)` 的 FUA 位。

## 许可

`LICENSE` 为 BSD-2-Clause-Patent。每个源文件的 SPDX 声明为准。

## Native22G100 physical media publication

An independent worker publishes the actual SystemOS block device before
OS. It does not wait for a filesystem-volume UUID before advertising OS:
346 proved that this pre-root gate can withhold the root device and trigger
the original mount deadline. The existing native cache-mount path still
checks the real SystemOS UUID and UFS ancestry after root is bound. Data
publication continues to wait for that root binding. No media or volume
success is manufactured. Repeated boot qualification remains separate.


##397 descriptor-copy lock boundary

The396 early boot reaches the real OS APFS checkpoint but does not publish
its root volume before manual recovery. A native read-only REC mount still
finds its expected UUID and reads SystemVersion.plist. No user process has
started at this stop, so the newly compiled HAL is not executing.

Match ShengUfs's per-window bounce boundary: native memory-descriptor copies
run outside the shared UFS queue lock. The resident window buffer remains
protected by its own mutex. Hardware DMA completion and the copy of shared
payload into/out of the resident buffer remain under the host lock. Partial
writes retain window serialization, declared disjoint bounds, FUA and actual
command/response checks. This removes the controller-to-VM lock dependency;
actual resolution of the startup stall remains device qualification.


##401 ordered native media lifecycle

400 again stops at root UUID discovery after a valid OS checkpoint read;
397's descriptor-copy lock repair alone did not establish repeated boots.
401 replaces the root-first auxiliary callback with Sheng's owner-retained
SystemOS/Data/OS publication. Actual selected UUID and registry ancestry
are checked for each volume with the upstream bounded wait. Started devices
stay retained on a subsequent failure. No native deadline is extended and
no filesystem or DMA success is invented. Device qualification is separate.
