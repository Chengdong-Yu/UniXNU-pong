# Pong 22G100 上游 GPU/Metal 缺项接入

来源为 UniXNU main e2fdae4（本地合并5420db0）、Sheng2d4b58b、
AdrenoMetal e82788d 和 Adreno7406fa7bae。后两者重新 fetch 后没有新的代码
提交。Pong 为 A730，Darwin24/arm64e/4KiB，不能用 A740 的抢占 MMIO、
上下文保存布局及固件代替实际板级实现。

## 208 实际证据与修复

207 的 SpringBoard commit4 在内核提交重试中等约512ms，实际 runtime
event-hold 为零。单环已安装页表的客户端可不断补充工作，另一进程拿不到
切换机会。208 对真实等待提交按当前队列优先级和年龄准入；高优先级请求
阻止低优先级继续补充，普通请求4ms后令当前页表让出，16ms老化限制饥饿。
过期 ticket 不持有 BO/fence，真实 fence 和旧页表 cache drain 均保留。

208 四次45秒 USB 捕获没有 CP/SMMU fault 或 DeviceLost；记录到一次
SpringBoard submit18.6ms，随后42.2ms；admission 最大等待45.4ms。场景并非
受控基准，不能据此声称已达到目标帧率。实际帧输出仍有慢帧，但一段活动
输出约50帧/秒。`gmem=1/sysmem=0` 确认存在真正 GMEM pass。

208 还接入上游细分曲面函数元数据、管线描述、factor buffer/scale、四种
patch draw、间接 compute 派发、真实 Metal 错误分类。native DeviceLost
在 iOS 以 AccessRevoked 表达，未伪造命令成功。

## 209 补齐的上游生产接口

| 项目 | 目标实现 |
| --- | --- |
| iconservicesagent | 原生设备/队列以及最多8个有draw/dispatch的完成命令记录，使用现有 GPU trace |
| Core Image 内核 | 真实 TYPE5 external-function 枚举、原始 library/bitcode 生命周期、CI函数身份 |
| source/stitch compiler | 同版原生 MTLCompiler 导出，源码请求13和DAG请求14；调用前检查可用性及回复边界 |
| 编译缓存 | 同用户、编译器构建及完整请求决定的缓存；独立大栈编译，错误保留 |
| 未给定函数常量 | 仅实际 FunctionConstant refusal 后尝试上游 zero-rest 专化；不吞掉其他错误 |
| 自动 heap | 无法放入自动 heap 的普通纹理由实际独立分配承接；placement heap仍严格保留别名布局 |
| 纹理状态 | swizzle、rotation、framebufferOnly/isDrawable向真实运行时传递 |
| no-copy remap | 核对实际 VM 对象及偏移；同 VA 已换页时通知运行时重新导入，不复用旧物理页 |
| 统计 | 实际 memory/pass/texture/cache/stage/allocation/remap计数，无虚构数值 |

同版22G100 MTLCompiler 的真实导出包含 MTLCodeGenServiceCreate、
BuildRequest、Destroy、SetPluginPath；前端不使用27版二进制偏移。
既有参数缓冲、真实IOSurface交接、fence、缓存维护、GMEM交换修复保留。
共享缓存、spare老化/内存压力/分配失败回收、room worker复用及retired释放
已在本地运行时中存在，本轮没有将它们回退。生产 C ABI 对照剩余两项是
测试 AIR 夹具，未随手机运行镜像加载；不执行像素自测或benchmark。

## 蜂窝和壁纸文件服务

208 已接入真实 DS/AT 通道、ADSP/MPSS SysMon生命周期交换、RMTFS和
memshare端点。实机 MPSS 仍在约60秒后初始化 watchdog；有未处理的
`SSM_RTR_MODEM_APPS` 打开，DS未up、没有成功SysMon ACK。它是后续实际
安全服务/初始化依赖线索，不能声称已接通 SIM 或移动数据。

原生 CommCenter/helper endpoint 和DT物理baseband节点启用，未冒充Apple
基带芯片或生成SIM/联网成功。IPA5.1/GSI、受信服务和22G100ABM仍需真正接通。

FileProvider 缓存修复已进入执行但部分目录仍取不到；209增加通过原生MCM
恢复当前扩展确有entitlement的组容器，失败仍走原生错误，无随机UUID目录
或伪造token。PridePoster仍有独立MPSDevice支持拒绝，未强行宣称AppleGPUfamily。

## 构建与部署

209 采用208配套源内核，重建整套匹配Rust/ObjC/PAC/插件并启用有界GPU trace。
仅写入OS改动bands，Data128GB/SystemOS/锁屏音效偏好保留。不安排普通自动
重启，不开PR或push，设备启动后留运行。设备结果在读取后追加。
