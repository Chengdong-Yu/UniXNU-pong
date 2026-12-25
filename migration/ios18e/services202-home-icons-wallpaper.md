# 原生应用图标与壁纸选择修复

目标：iPhone17,2 /22G100 /Darwin24 /arm64e，Pong SM8475/A730。

## 设备证据

201的LS代理229项有效，但真实IconState只剩电话、设置、Image Playground、Vision Pro及Sileo，小组件不等于应用图标。41个完整restore应用仍在系统目录。该轮WeatherPoster的真实崩溃为`newArgumentEncoderWithBufferIndex:`未实现。打开壁纸预览后Preferences、WeatherPoster、PridePoster因16个GPU客户端名额耗尽而创建失败。随后scanout发生秒级等待，SpringBoard由BacklightServices看门狗终止。

PMIC报告外接电源、满电，不再修改接电/充电策略，遵循用户最新指示。用户关闭的锁屏音效偏好也不改变。

## 修改

- 标记实际完整的同版restore应用，仅对该清单执行一次图标恢复。启动前备份真实IconState，保留已有页、文件夹、小组件和dock，追加缺失应用图标。要求真实主程序存在且可执行，隐藏/内部/后台组件不进入恢复清单。图标布局不会伪造安装状态或绕过原生启动条件。
- 原生GPU客户端、独立页表、队列身份、回收缓存容量统一到32。保留原有16个窗口的配额，额外客户端使用各自独立页表中的256MiB窗口；不预留对应物理显存，不修改A730寄存器或ABI1。
- 将每个客户端约8MiB页表的分配、置零和拓扑准备移出全局GPU锁；已真实退役并从SMMU移除的页表backing也在锁外释放；ASID发布、映射及实际表切换仍串行，保留真实fence和故障隔离。
- 接通运行时已有的AIR反射参数编码：函数buffer-index布局、大小/对齐、目标buffer/array element、buffer/texture/sampler写入、常量数据和嵌套参数编码。原生VFX继续使用真实GPU资源，范围或不支持的布局保留真实错误。
- PAC回调边界、GPU完成通知、原生USB配对、Wi-Fi、亮度及所有用户数据保持当前实现。

## 构建与设备界限

完整arm64e内核编译成功，27项原生组件闭包0未解析。Metal前端和原生应用助手编译成功。Rust arm64e链接、配套系统区块安装与设备观测完成后追加结果。没有运行基准、镜像哈希、镜像回读比较或新增PR。


## 主机构建与部署

arm64e Rust运行时和Metal前端均编译成功，PAC间接回调重写保留。最终完整内核及27项原生闭包再次构建成功。系统分两次提交11和5个变更band，共128MiB写入，SystemOS和128GB Data未重写。实际临时启动使用`services202/boot-qualified/pong-xnu-initial.img`，Sending2.702s /Booting10.134s均OKAY。首段运行日志确认原生LS229有效以及60秒桌面、状态栏主队列metadata正常返回，尚不能代替图标布局保留/壁纸交互的设备结果。按用户最新指示，观察后显式回REC，不设置普通重启定时器。


## 设备结果

实际启动日志记录恢复39个缺失图标、启动前助手exit0，原生LS229有效0拒绝。USB连续采集180秒，60/170秒SpringBoard主队列metadata均完整返回，桌面/状态栏窗口存在，未捕获新的panic、GPU客户端创建失败或scanout等待超时。

按用户指示，通过USB命令显式返回REC，ADB5038确认recovery。REC读取的真实IconState由5个应用图标/2页变为44个图标/4页，页面唯一标识数也为4，39个恢复项全部保留。原5图标布局备份与一次性恢复记录均存在。应用数据、接电策略和锁屏音效偏好未修改。

本轮未由主机操作手机的壁纸选择界面，不能把启动观察当作壁纸交互流畅度或所有壁纸着色器已完全正确的证明。当前手机留在REC，无普通自动重启定时器，未创建或更新PR。
