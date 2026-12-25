# Pong 22G100 GMEM、壁纸文件服务与 RMTFS

206 实机仍记录 MPSS 初始化 watchdog，服务定位请求已响应，但没有收到
memshare 请求。WeatherPoster 没有再出现205的 missing-selector 崩溃报告；
PridePoster 则仍在原生 MPSDevice 初始化断言退出。文件提供程序已有原版
document-group plist、签名权限和真实 AppGroup，但原生文档 URL 缓存为空。

## 本轮修改

- UniXNU 合入最新 main（本地合并5420db0，来源e2fdae4），Sheng 更新到
  2d4b58b。保留 Pong profile、板级 override、已有本地脚本和设备 workflow。
  此次上游增量未改变 Adreno740/AdrenoMetal pin，未虚构新的 GPU 源码差异。
- Metal 插件开启 `gmem,nocb`，保留 Turnip 的 tile-fit、空区域和不兼容 pass
  限制、memory-side transfer swap、transient 附件策略。独立进程页表、旧表
  cache drain、真实 fence 和单环 A730 所有权继续生效。`pong_gpu_gmem=0`
  可选择原 SYSMEM 路径，未复制 A740 双环抢占寄存器。
- 仅在22G100 LocalStorage/Photos 原生扩展中修复缺失的文档 URL：核对原始
  bundle 声明和当前进程真实 application-group entitlement，向原生文件管理器
  获取实际组容器；确认归当前用户所有后，建立原生 `File Provider Storage`
  目录并填充匹配类型的缓存。无有效权限或目录时保留原生错误。
- 新增 RMTFS QMI14/version1/instance0，支持 OPEN、CLOSE、ALLOC_BUFF、
  RW_IOVEC 和设备错误查询。只读取本机原厂四份 NV 副本，读写有界且全量检查
  scatter list；写入保存于本次启动的 RAM shadow，不改原厂 Android NV。
- RMTFS 使用独立 pinned 连续2.5MiB真实低地址 RAM，先通过 SCM 将 HLOS/MSS
  共享权限落实，再回复物理地址。CPU/MPSS 交接维护实际 cache；不使用 REC
  动态 CMA 地址、不与 memshare/audio/USB 共用 DMA。

## 当前验证边界

arm64e 源内核、原生服务适配器和 GMEM 插件已编译；原版 Metal/Rust/PAC
运行时使用206配套版本。只安装 OS 改动 bands，Data128GB、SystemOS、锁屏
音效偏好和已工作的外围驱动保留。

移动数据仍需实际 RMTFS/MPSS 运行证据、IPA5.1/GSI 和22G100 ABM 适配；
不发布伪造 SIM/注册/在线状态。PridePoster 的原生 MPSDevice 支持仍单独待解，
不会通过冒充 Apple GPU family 消除其断言。实机结果在部署后追加。
