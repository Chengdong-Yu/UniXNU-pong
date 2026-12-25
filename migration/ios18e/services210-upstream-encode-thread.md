# 上游编码线程与 22G100 壁纸预览

209 已实际进入图形运行路径并持续输出帧，无捕获到的新CP/SMMU fault或
DeviceLost；仍有慢帧和 PridePoster 的原生 MPSDevice 拒绝，不能声称所有
壁纸或界面性能已修复。此前补齐的 Core Image/icon/VM remap 功能继续保留。

## 编码路径

参照 AdrenoMetal 的 EncodeBatch/EncodeThread，把剩余的同步编码路径接入
可复用 closure arena：16KiB块、每批最多64次调用、独立交互QoS线程，并
在实际CoreAnimation调用线程使用固定策略时继承其调度策略和优先级。
输入字节在调用时快照，资源及原始所有者保持至实际编码/完成；不会在工作
线程读已失效的调用者栈指针。创建、setter、event、end/resolve和commit都
进入同一顺序队列，CPU侧批次排空后才执行原生wait或资源依赖查询。

公开状态在已commit而尚未交给运行时期间正确显示Committed，真实scheduled
和completed回调仍由运行时/GPU推进。未实现硬件抢占，也没有提前返回GPU
完成、删除cache维护或抹掉command error。线程创建失败保留同步执行路径。
`PONG_METAL_ENCODE_SYNC=1`可选择同步编码路径作回退。

## 壁纸文件提供程序

同版原生MCM元数据确认`MCMContainer`具有
`containerWithIdentifier:createIfNecessary:existed:error:`以及`url`方法。
显式加载本版MobileContainerManager，再获取已entitled的实际组容器；不按
随机UUID扫描或伪造容器权限。保留原生组访问拒绝及MPS不支持的错误。

## 构建和更新

仅修改配套前端与文件服务适配器，源内核仍使用208。保持209完整Rust/PAC
archive和插件ABI。arm64e前端及原生适配器已编译，匹配插件重建。
OS新源捕获曾因主机空间不足中断，在手机保持REC且未发生文件系统写入的
条件下，从最后已完成写入的进度续读尾部。完整捕获后才推进存储记录，随后
继续begin/stage/finish及改动bands安装。无镜像hash或回读比较，Data保留。

实机结果在启动后追加。普通自动重启关闭，panic自动REC保留；不push或PR。
