# 22G100：浏览器兼容编码、原生软件铃声与实际QMI

## 浏览器

用户反馈215页面仍显示异常。214/215已不再捕获213的render-pass Arc崩溃，但不能把进程存活当作画面正确。

Safari/WebKit回到即时编码路径，保持描述符和绑定在调用期间的原生生命周期；保留214独立render-pass资源快照、真实GPU、O3和release/fatLTO。浏览器不再将原生多采样纹理、pipeline和resolve重写为单采样，保留原请求。采用兼容SYSMEM基线，满足条件的lazy transient附件仍可使用GMEM；其他系统UI继续使用已接入的异步编码/GMEM策略。

## 设置铃声

原生系统实际记录SpringBoard/audiomxd三个音频factory入口已连接，但设置内预览仍无声。Data中的音量迁移标记全部来自旧146/147代，`lock-audio=false`；保留用户关闭锁屏音效偏好。

修复两处迁移遗漏：

1. 音量初始化标记按22G100独立命名，通过原生AVSystemController核对Audio/Video、Ringtone类别，成功后仍只初始化一次，后续保留用户音量。
2. 原生iPhone铃声catalog未执行旧iPad阶段的软件ALAC转换。216在同版当前OS上转换真实M4R音轨，保留铃声路径、ID、资源和原生ToneLibrary播放器；原始资源留在本机work目录，不上传。

原生HAL使用S16，目录转换明确选择ALAC16，避免afconvert默认ALAC32令AAC资源无意义膨胀。当前OS容器已无可用快照，空间不足以放完整软件铃声；在OS后方的未使用UFS区间内将容器由8279556096扩至9663676416字节（9GiB），原位置和UUID不变，未移动或改变Data/SystemOS。只安装改动band，并在全部数据写入后最后提交必要的4KiB窗口目录。新增`--grow-os`路径限制同位置/同UUID、最多2GiB增长且拒绝窗口重叠；目录所需校验和不用于镜像校验或回读比较。

保留215的AudioConverterNew/NewSpecific/NewWithOptions及软件decoder选择，实际成功/错误不改写。每进程最多16条factory/解码结果写入自己的Caches，避免ExtensionKit/Settings stderr未进入console时无法区分未接入和解码拒绝；不记录媒体内容。

## 基带

在已持续运行的MPSS、43个实际服务、RMTFS和PAS15基础上，为下一步iOS QMUX桥接接入三个真实只读请求：DMS GetRevision、NAS GetServingSystem、UIM GetCardStatus。仅向实际服务发现给出的node/port发送QMI，核对响应transaction/message/result后记录状态；最多三次请求及有界超时。

记录真实SIM卡数量/状态、NAS注册与CS/PS附着，固件revision只记录是否存在，不输出IMEI/ICCID/IMSI或运营商/用户内容。没有执行SIM解锁、修改NV或假注册/联网。iOS ABM桥及IPA/GSI数据通路仍须独立接通，不能由这些请求的成功推断已完成。

## 构建与设备

新arm64e源内核、原生映射与配套组件分别构建。保留214的UEFI低32位RMTFS lease、触摸IRQ、亮度、Wi-Fi、实际音频硬件和128GB Data。更新依据REC当前OS只写改动band，不开启普通自动重启，不开PR/push；结果在临时启动后追加。

## 216实际设备结果

78个原生M4R完成ALAC16转换。新系统只写改动band并最后提交扩大到9GiB的OS窗口目录，Data/SystemOS完整保留。Fastboot Sending2.718s、Booting10.172s均OKAY，原生USB继续枚举iPhone。

USB实际记录audiomxd创建AAC软件decoder返回0，随后原生HAL/DSP路径消费非零S16→Q31 PCM。此结果证明调用和解码路径前进，不代替手机可听铃声验收。Safari/WebKit的即时编码/原生采样策略已部署，网页视觉结果仍由实际设备观察，不能由未出现新崩溃宣称正确。

基带保持43个实际QRTR服务、SSM/DS up和PAS15认证成功；新增真实DMS固件revision和UIM卡槽状态回复。UIM报告两个卡槽，第一卡槽原始状态值2；不将其解释为插有两张SIM或网络注册。NAS查询尚未返回有效状态（有3次错误），iOS ABM/IPA数据通路仍待后续接入。普通自动重启关闭，最终留系统运行。
