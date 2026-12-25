# 22G100 Sahara 启动寄存器与移动数据接入

本轮重新阅读 UniXNU 的 porting/baseband 和 drivers/qcom-baseband，按 modem/QMI、iOS桥、IPA/GSI、网络会话分层，不把蜂窝入口或Apple软件兼容发布当作数据联网。

## 实际停点

229已修复当前源码的USB电源顺序及QUP5共享归属。Mac原生配对与会话成功，4轮抓取后串口REC命令成功、ADB5037 recovery实际确认。真实MPSS保持44个QRTR服务，并从实际DMS2/0x25查询取得15位IMEI；不记录号码内容。原生ABM仍每20秒重试、BBUpdater98，QMUX收发为0。

本轮pstore首次完整暴露方法形状：原生BBUpdater在sahara打开后立即同步调用selector5，register4，structure output96bytes。旧Pong桥只支持PBL上的register0/3、长度最多32，因此没进入Sahara读写阶段。

## 适配

让两个真实软件启动通道共享有界readRegister接口。保留actualPong serial和Mav24软件协议chip profile。register4只接受已确认的32/96字节，返回上游QcomBaseband既有的BBULoader软件默认数据；同一32字节常量确实存在于本机22G100 libBBUpdaterDynamic UUID8d99eb0a8c7d310bace3504c528f5ed3的0x21d789d88。96字节结构其余部分清零，保持原生请求长度。它只描述不执行Apple镜像的兼容端点，不是物理X65熔丝、公钥或Apple证书，不声称通过签名验证。未知寄存器仍返回不支持。

## 必须继续接入的层

- 原生ABM/Sahara接受后才验证QMUX CTL、实际QMI和SIM。
- 物理IPA5.1/GSI3.0目前只有实际IP0投票和PAS15签名固件认证；还没有完整端点、DMA ring和INIT_DRIVER/INIT_COMPLETE，不能复制SC7180 IPA4.2寄存器或伪造ready。
- 真实WDS会话、DPM/WDA/QMAP、pdp_ip地址/路由/DNS仍待物理数据通路完成。
- actual operating_mode5与UIM缺卡结果保留，不伪造ONLINE、SIM或网络注册。

保留229 USB/Glyph修复、128GB Data和用户偏好；只写本次OS修改区块。无PR/push。

## 原厂 IPA5.1 对照

NothingOSS同版ipa-utils.c的IPA_5_1表将APPS_WAN_PROD映射为endpoint2/GSI11，将APPS_WAN_CONS映射为endpoint23/GSI1；与Coachz的endpoint1/9不同。PongDT的AP IOVA范围为0x20000000..0x40000000，SID1472，DMA coherent，并要求本机GSI3.0。后续DPM硬件端口和INIT_DRIVER必须采用这些实际端点及真实ring状态，不把上游IPA4.2常量直接连到Pong。

## 230 实机结果

完整arm64e源内核编译成功，27组件闭包0未解析，只更新5个OS bands/40MiB。实际Sahara register4/96字节、register3/24字节、register0/4字节均成功，BBUpdater98首阶段查询错误消失；后续变为原生performBootup结果缺少done，尚无QMUX收发。4轮USB抓取完成，原生Mac pairing/session与diagnostics仍全部0；串口REC成功，ADB5037 recovery与本轮pstore均确认。Data128未修改。

下一步保留原始BBUpdater输出/错误，以仅限22G100 CommCenter的有界观察记录其协议状态/键名，不输出IMEI、SIM、证书或任意字符串，不把非done改成done。手机当前留REC。
