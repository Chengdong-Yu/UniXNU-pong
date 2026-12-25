# 22G100 壁纸管线与 Pong memshare

## 实际故障

services205 的 WeatherPoster 已越过旧函数常量类型转换，随后在 VFX 调用
`setVertexAmplificationCount:viewMappings:` 时因前端缺少 selector 退出。
同轮原生 pipeline journal 记录 `vfx::api::applySystemTreatments` 缺少 linked
function。它们是接口未传递，不能通过返回空对象或删除 shader 调用修复。

LocalStorageFileProvider 和 PhotosFileProvider 的崩溃栈落在原生
`documentStorageURL`。同版 FileProvider 的断言指出文档组目录为空，需继续
检查真实应用组容器及权限；这与 GPU 命令完成不同，不能归为同一故障。

MPSS 已完成 PAS4 认证和 QRTR 服务发布，但随后仍报告初始化 watchdog。
services205 的 domain locator 没有解除该阻塞，不能据此认定蜂窝已可用。

## 本轮实现

- render/compute descriptor 传递真实公开及私有 linked functions，保留不支持
  binary/grouped 链接的原生错误。
- vertex amplification 的数量、两个原生 uint32 view mapping 字段和 pipeline
  最大值通过配套 C/Rust ABI 传入已有运行时；实际设备能力及 draw 验证保留。
- 使用新 Rust archive 重新生成 PAC 边界和 Metal 插件，目标仍为 arm64e/22G100。
- 新增 Pong 原厂 heap-mem QMI 服务：0x34、version1、instance1。client1 容量
  取原厂设备树的 5MiB；client0/2 的声明容量仍为零。请求在 MPSS 工作线程处理，
  不在 GLINK 接收回调执行分配或安全调用。
- 分配实际 pinned、连续、4KiB 对齐内存，并在告知 modem 前清理 AP cache、
  通过真实 SCM MP_ASSIGN 将 HLOS 页权限交给 MSS_MSA。只在安全调用成功后
  返回该物理范围。free 校验请求者及完整范围，先回收安全权限再释放；未知
  权限状态保留内存隔离，不返回虚构成功。
- 不使用 REC 的动态 CMA 地址作为 XNU 保留内存，不改写原厂 NV，不套用
  SC7180 的 IPA4.2 寄存器。RMTFS、IPA5.1 和原生 ABM 仍需后续接通。

## 编译与实机

Rust、Metal 前端、配套插件和 arm64e 内核编译完成。实机结果另行记录；主机
编译或临时启动成功不代表壁纸选择、SIM 注册及移动数据已工作。仅增量写入
OS 改动，保留 Data、SystemOS 和用户关闭锁屏音效的偏好。不安排普通定时重启。
