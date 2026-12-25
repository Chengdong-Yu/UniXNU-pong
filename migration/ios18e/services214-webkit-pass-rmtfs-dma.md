# 22G100：WebKit异步纹理所有权与RMTFS低地址内存

## 原生故障

213已越过原来的Safari应用启动异常。WebKit GPU进程随后重复SIGSEGV/SIGBUS，栈为`nmb_render_encoder_new`→`NBCommandBuffer renderCommandEncoderWithDescriptor`的异步闭包→编码worker。实际指令在克隆attachment纹理的Rust Arc引用时访问已无效的句柄。不能通过禁用GPU或把渲染错误改成成功解决。

213基带实际PAS15签名固件认证成功、SSM通道打开、收到SysMon ACK；RMTFS两个NV OPEN均成功。新的失败为ALLOC_BUFF：XNU连续页分配器无法找到640个低于4GiB的页，MPSS随后记录`get_buffer on RMTS returned failure`。这与之前拒绝NV文件的错误不同。

## 修复

- 新增不透明的原生render-pass snapshot C ABI。在调用方attachment/visibility资源仍有效时克隆真实runtime Texture/Buffer引用；异步闭包持有这个快照，编码后由真实runtime/GPU所有权继续保活。保留异步编码、O3、真实错误、resolve及fence。
- UEFI为`pong-rmtfs-dma`单独申请640页EfiReservedMemoryType内存，地址低于4GiB。ADT填入实际分配结果；失败时填零，不借用音频、USB、metadata或任意Android CMA地址。
- XNU验证实际lease的大小、对齐及与其他消费者不重叠后映射，经过原有安全内存共享才向modem返回地址。保留NV RAM shadow、不写原厂分区。
- Safari/WebContent/GPU/assetsd复用已有、限定两个转换服务名的NSXPC→Mach服务适配。22G100的实际转换器是LaunchDaemon Mach端点；不把原版`XPCService=false`伪装成可实例化XPC bundle。
- 软件视频解码目标使用同版实际的`com.apple.photos.VideoConversionService`执行文件名。软件解码与Metal渲染保持独立，未伪造解码格式支持。

## 构建

完整arm64e内核、27组件原生绑定闭包、新DarwinBoot已构建。Rust release/fatLTO、O3前端、PAC边界和匹配Metal插件已编译；保留现有Turnip、原生184路径primelist与其他外设配置。OS基于REC当前文件系统作增量更新，Data/SystemOS不重置。实机结果单独追加；不开PR/push。

## 214实际设备结果

Fastboot Sending2.691s、Booting10.172s均OKAY，USB继续枚举为原配对设备。当前USB采集窗口记录MPSS stage8/error0、43个QRTR服务、SSM up、SysMon ACK和DS/AT通道up，实际收到2个AT数据包；不再在先前NV OPEN或低地址共享缓冲区处分配失败。PAS15实际认证成功。

GPU持续出现真实显示更新，早期2047次准入记录的最大等待4426µs。此窗口没有浏览器新启动记录，不能把空闲显示间隔当作低帧率基准，也不能由未观察到崩溃宣称Safari页面已验证。真实页面显示、软件解码会话和持续慢帧仍需观察。ABM/QMI到iOS及IPA/GSI数据通路尚待接入，未宣称SIM注册或蜂窝数据联网。设备留在系统，普通自动重启关闭。
