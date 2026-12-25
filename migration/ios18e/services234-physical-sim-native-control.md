# 物理SIM能力与原生蜂窝控制交接

## 本轮实际结果

从用户手动进入的REC读取233本轮pstore和Data日志。Mac原生配对/session/diagnostics均成功，原生IMEI查询返回15位实际DMS号码；只记录存在/长度。真实UIM发布两槽，CardState2/CardError3表示没有收到ATR，不代表已正常插卡。NAS响应未注册、radio状态为Offline。原生BBU已实际交接PAS固件所有者，但下一阶段Engage仍超时、QMUX业务流量为0，不能把入口出现称为移动数据可用。

## 本轮改动

- 根据同版22G100 MobileGestalt导出，补SIMCapability真实硬件叶子和DeviceHasEmbeddedSIMOnlyBoard的原生混淆键别名；将物理SIM能力接入MobileGestaltHelper，避免缓存消费者继续使用美版eSIM-only默认值。iPhone17,2/D94AP显示身份保持；Pong的物理SIM能力按实际Cape板级而非美国销售地区决定。
- 保留真实SIM卡槽/卡状态、真实IMEI及原生无值回退，不生成第二IMEI、ICCID或SIM已插入状态。原厂DT确有nt,slot_check GPIO133/137，尚未取得驱动确认的有效电平，因此不盲写GPIO或把未知托盘状态当已插入。
- 按QcomBaseband公开协议补BSP ChipInformation回复，使用与本软件启动桥一致的协议chip profile和实际Pong SoC serial。标准QMI仍送真实QRTR端点，其余未实现的私有请求返回不支持。
- 对原生异步读取记录实际拷贝数、Mach通知交付结果和失败计数；只前8次输出，后续仅记录错误，检查Engage是否卡在真实读/完成交接，绝不伪造异步成功或SIM/网络应答。
- 路径helper增加实际通用/专用MG能力查询，核对物理SIM与eSIM-only判定，不输出SIM或IMEI内容。

保留当前USB/RPMh/QUP5修复、Glyph、WiFi、GPU、音频、128GB Data及用户偏好。按用户要求增量OS写入、临时启动后抓日志并留REC。无PR/push。

文档依据：https://unixnu.com/zh/porting/baseband 与 https://unixnu.com/zh/drivers/qcom-baseband 。移动数据还需要原生ABM/QMUX、实际SIM/NAS和IPA5.1/GSI3.0的DPM/WDA/WDS/PDP数据链路；上游Coachz IPA4.2地址和端点不直接套用。

新增显式USB命令`modem online`：仅在真实MPSS ready时将请求排入现有QRTR owner，按libqmi DMS0x2e/TLV1/ONLINE0发给实际发现的DMS端点。命令本身不宣称ONLINE，实际应答后重新读取DMS模式、NAS和UIM。默认启动不强制发送，不覆盖用户飞行模式；本轮按用户接通蜂窝的授权在第二段抓取中发出一次，记录真实拒绝/成功。没有NV/EFS写入或模拟网络状态。
