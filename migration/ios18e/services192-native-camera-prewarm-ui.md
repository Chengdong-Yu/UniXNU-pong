# Native camera prerequisite and actual UI observation

191 已补齐真实 pipeline reflection 和 function-constant `required` getter，相机的下一处崩溃已在实际 IPS/CDC 中确定：CMCapture 的 `__FigCapturePreloadShadersInternal_block_invoke_2` 预热 IntelligentDistortionCorrectionV1，创建 `MPSMatrixDecompositionCholesky` 时没有 MPSDevice 并断言。没有证据表明这是 CP/SMMU 故障，也不能靠冒充 Apple GPU family 或返回空成功对象修复。

22G100 cameracaptured 本体在实际 VA0x100000e7c 调用导出的 `void FigCapturePreloadShaders(void)`，随后独立启动 SourceServer、ViewfinderServer、SessionServer 和 FlashlightServer。192 只对 cameracaptured/22G100 的这个可选 void 预热入口做板级门控：Pong尚无相机ISP/transport，记录SKIP后继续原生服务器初始化。其他进程或OS调用继续原函数；不伪造相机、MPS或拍摄成功，不覆盖真正的内核panic/断言。未来接入相机transport时应移除此门控并完成实际MPS后端。

增加独立的、限于 SpringBoard/22G100 的原生UI观测库：60/170秒各枚举一次实际windows，记录可见性、frame、root controller，并通过原生UIKit生成实际window快照保存至用户Data日志。该观测不创建窗口、不修改展示状态、不代表物理panel或GPU完成验证。异常只终止可选观测，不终止正常boot。

静态init的注入规则有界追加在ElleKit规则之前，仅选择存在且root拥有、不可被普通用户修改的动态库。原有UI/USB/codec/container规则不变。准备脚本在native22G100/arm64e配置中可重建和安装两个适配器；没有复制旧22H374镜像地址。

本轮使用191实际REC文件系统捕获作为改动基线，只写修改OS bands，保留128GB Data、用户关闭lock-audio的偏好、WiFi/亮度/HID/USB/音频和GPU源码。启动采集结束显式回REC并保留实际pstore，不设正常自动重启计时器。
