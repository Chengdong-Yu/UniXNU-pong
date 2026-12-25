# 22G100 蜂窝部件异常：ABM 固件路径与 PCI 控制服务

## 本轮证据

222灯带已获用户确认可正常亮起，本轮保留该实现。用户反馈“部件与维修”报告蜂窝网络部件异常。

真实222基带健康文件 `/private/var/wireless/Library/Logs/log-bb-live-stats.txt` 记录：`modem boot up failure [Baseband Firmware Path Not Found]`。AppleBasebandManager HealthEventDB记录一次硬复位、就绪时间为0。MPSS仍43个QRTR服务、原生AppleBaseband已self-identify，QMUX opens=0，说明是原生ABM启动未完成，不能用这些结果宣称蜂窝已注册。

## 文档与22G100适配

依据UniXNU基带文档的板级、控制桥、原生启动文件和数据面分层，未照搬21H461的CommCenter指令地址。文档中的postponement-ticket条件位于后续Internet上下文；当前尚无证据走到该阶段，故不盲改其分支，也不伪造票据、激活、SIM或维修鉴定结果。

原始22G100 libTelephonyCapabilities实际包含 `/usr/local/standalone/firmware/Baseband/Mav24`。本机已下载该版本原始Mav24-1.70.02.Release.bbfw，但以前没有将其内容暴露给原生ABM。新stage_native_firmware将19个原始文件放在此目录，旧 `/usr/standalone/firmware/Baseband/Mav24` 指向同一只读输入，保留原文件名及Info/Options。不把Apple固件交给Pong PAS4/PAS15；Pong MPSS、IPA及原厂NV输入完全独立。准备脚本新增明确的可选native-baseband-firmware输入，私有文件不入Git。

## 控制桥与实际版本

增加实际MPSS owner的AppleBasebandPCIControl/原生UserClient。open/close跟随真实ready状态，三字异步引用及64KiB地址/长度边界经过原生ABI检查。未实现的原始固件诊断读取返回NotReady，未执行的远端过滤设置返回Unsupported，不用零数据冒充成功。控制器与QMUX仍由同一实际MPSS线程管理，保留断链、队列和端口退役。

DMS GetRevision回复匹配endpoint/transaction/result后，实际ASCII版本通过PongFirmwareRevision发布，并连接MG的BasebandVersion/BasebandFirmwareVersion查询；不使用Apple包的1.70.02冒充实际Pong modem版本。断链撤销该属性。新增低频控制器调用计数，用于确认iOS是否真正打开和调用这些接口。

## 资格边界

本轮主机内核、原生PAC绑定和用户库编译完成。设备日志单独补充。未清除维修/健康历史，也未强制返回“原装/鉴定正常”。完整ABM引导、原生QMUX客户、SIM注册及IPA5.1/GSI3.0数据面仍需真实结果验收。128GB Data、USB配对、Wi-Fi、已验收Glyph、GPU/音频和用户偏好保留；不开PR、不推送。

## 223实机结果及后续

Sending/Booting均OKAY，四段USB抓取完成，170秒SpringBoard16窗口/10可见。Mac原生配对/session成功，诊断IORegistry实际读到AppleBasebandPCIControlUserClient。实际DMS版本已发布，44个QRTR服务；但native_control_opens=0、QMUXopens=0，board_calls=19/lastselector22。用户确认蜂窝故障提示仍在。实际原生路径报告发现firmwarePath仍为空、personalized路径没有Mav24子目录，健康文件仍记录FirmwarePathNotFound；224补软件family和原生报告namespace，并按用户明确要求加入可撤销Pong专用检查适用性策略。
