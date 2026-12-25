# 22G100 function-constant getter

190 实机已越过 CCPortrait 的 `self.arguments` 断言。随后 cameracaptured 每次启动均抛出真实 Objective-C 异常：`-[NBFunctionConstant required]: unrecognized selector`。这个结果验证了管线反射接入后继续推进到新的原生调用点，不是反射已完全通过的结论。

当前类仅按公共声明自动生成 `isRequired` getter。22G100 原生消费者请求 `required`。191 让两个 selector 返回同一实际 AIR function-constant metadata 的 required 位，不伪造常量、参数或硬件能力。沿用190真实反射实现、原有异步 QoS 和错误处理；只重新编译/链接前端及 matching Metal bundle，内核仍为已启动的189。

190 四轮45秒 CDC 已保存，随后显式串口 REC 返回0，ADB 确认 recovery，pstore 保存成功。实际 SpringBoard 180秒快照为20线程，主线程位于 CFRunLoop / UIApplication `_run`；这说明原先 migration 等待已解除，不证明屏幕已显示可用桌面。原生 Photos/TCC 拒绝及不支持的私有 heap resource flags 仍需按实际语义继续适配，不能通过禁用断言或清除未知位隐瞒。

191 安装以新的 REC APFS 捕获为基线，只写改动的 OS bands，保留128GB Data和用户关闭锁屏音效的设置。按用户要求启动采集后显式返回并停留 REC。

## 实机结果

191 的 Sending/Booting 均 OKAY，104MiB/13个 OS bands 已提交，Data/SystemOS 保留。四轮45秒 CDC 中此前 `self.arguments` 和 `NBFunctionConstant.required` 两类异常均未再出现；仍有实际 framebuffer/GPU 完成记录，未捕获 kernel panic。相机现在推进到原生 `MPSMatrixDecompositionCholesky` 的 MPSDevice 初始化断言，这需要真正的 MPS 后端/能力适配，未用成功返回或空对象掩盖。Photos/TCC 拒绝仍未宣称解决。串口 REC 命令返回0，ADB确认 recovery，pstore保存成功；手机最终留在REC。可视桌面仍未直接确认。
