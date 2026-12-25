# 实际 IMEI、维修列表与启动路径收敛

## 实际状态

227临时boot Sending/Booting成功，但Mac侧USB未重新枚举，自动回REC命令没有发送成功，不把此轮标记为自动抓取/回REC成功。用户手动回REC后，真实pstore仍有原生launchd和SaharaHELLO记录，不能仅凭USB缺失宣称内核panic或证明新目录helper是根因。本轮恢复默认已验证的静态匹配namespace路径，新动态模式改为必须有明确root-owned opt-in marker，源码保留但不默认启用。

## IMEI

按公开libqmi定义新增实际DMS2 GetIDs0x25，使用TLV0x11的15位IMEI；回复必须匹配实际node/port、transaction、message及成功result。只接收15位数字/可选终止NUL且不是全零，未得到实际字段不生成占位标识。通过真实AppleBaseband provider发布PongModemIMEI，断链撤销；日志只记present，不打印内容。MG InternationalMobileEquipmentIdentity/IMEI和原生About缺值时读取此实际属性，不覆盖已有正常的原生值，不添加虚假的第二IMEI。原厂NV没有写入。

## 问题部件仍显示

实际22G100私有方法表证实CoreRepairUI的SystemHealthUI.extractBasebandSpecifiers:（v24@0:8@16）单独向维修列表添加蜂窝条目。此前CoreRepairCore的故障谓词已被调用，不足以覆盖这个UI路径。按用户明确要求的Pong跳过策略，本轮对准确CoreRepairUI UUID和原始函数前四条指令匹配后，覆盖首次构造前的列表append方法，同时保留runtime方法签名核对。只跳过baseband条目，不改其他电池/相机部件，真实诊断记录和网络状态不变。

MRBasebandComponentHandler上新增自身的通知显示getter覆盖及自身handleSUCase跳过，不修改其父类Method以免影响其他部件。没有返回Apple原装/校准/证书鉴定成功。

## 原生接口资格

保留Sahara实际ready-on-open握手，新增有界一次性native方法形状记录，确认此版libIOABP的read/write/寄存器操作是否到达驱动，记录只含方法号、参数数量、长度，不含地址或用户载荷。这与实际IMEI和维修UI修复一起进入本轮，不用仅加日志代替处理。

## 执行

匹配内核/用户库编译后增量写入OS，自动临时启动并抓取USB/原生健康记录，最后回到可由ADB确认的REC。128GB Data、工作Glyph、Wi-Fi、USB配对、GPU/音频及用户偏好保留。完整蜂窝启用、SIM注册和IPA5.1/GSI3.0仍以实际结果验收，不做镜像哈希、benchmark或PR/push。
