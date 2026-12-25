# Native22G100 Metal pipeline reflection

189 已通过实际 CDC 命令正常回到 REC。实机 pstore 证实 assetsd 自身能读取签名中的 `com.apple.private.tcc.allow` / `kTCCServicePhotos`，但原生 Photos/TCC 检查仍拒绝访问。该结果不等于 TCC 授权成功，不能改成全局允许或写入虚假的授权状态。

相机反复退出的原生 IPS 和 22G100 cache 代码已对应到 CCPortrait 的 `-[UniKernelInternal initWithName:metalLibrary:coreImageLibrary:pipelineLibrary:constants:]`：UniKernel.m 第272行要求 `self.arguments`。当前前端在所有 pipeline creation 的 reflection 输出位置固定返回 nil，而上游已提供真实着色器元数据反射。

190 移植上游的反射 JSON C ABI、shader binding/type 序列化及 Metal 原生反射类型子类。计算函数、计算 descriptor、渲染 descriptor 和现有异步入口统一返回实际函数的参数、buffer 大小/对齐、结构成员偏移、数组/指针、texture 和 threadgroup 信息。只在 `ArgumentInfo` 或 `BufferTypeInfo` 请求时构建，保持正常 pipeline 和失败语义；没有返回空的成功对象来绕过原生断言。

编译目标保持 arm64e/iOS18/22G100，重新构建 Rust PAC callback 边界配套 archive、前端及 discovery bundle。复用189已启动的内核、A730固件、ABI1提交和原生4KiB映射，不改动 Data、系统授权策略或工作中的外围驱动。系统分区以 REC 捕获的当前 APFS 为基线，仅安装修改的 bands。

主机编译结果与设备启动结果分别保存在 PongDev 的 services190 目录。设备采集完成后按用户要求留在 REC；在获得实际记录前不声称相机、TCC 或可视桌面已修复。

## 实机结果

190 的 Fastboot Sending/Booting 均 OKAY。4轮45秒 CDC 未捕获 kernel panic，GPU实际呈现继续。原先 `self.arguments` 断言不再出现；后续原生消费者调用 `NBFunctionConstant.required` 导致相机 SIGABRT，已在191补齐真实 getter。最终串口 REC 命令返回0，ADB确认 recovery，pstore已保存。不能将此轮报告为全部相机/图形功能完成。
