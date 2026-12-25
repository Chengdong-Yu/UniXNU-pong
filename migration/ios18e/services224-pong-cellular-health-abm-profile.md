# Pong 蜂窝鉴定适用性与 ABM 系列/路径

## 实际223结果

用户仍看到蜂窝问题提示，且明确授权尝试绕过此检查。原生只读libTelephonyCapabilities报告standalone firmwarePath为空，personalizedFirmwarePath为实际MSU preboot命名空间下Baseband根目录，未追加Mav24。此前19个原始文件已安装，但健康日志继续写Baseband Firmware Path Not Found。实际MPSS43/44服务、DMS版本存在；原生QMUX与PCIControl仍未打开。

## 修复软件ABI与目录

在/product加入baseband-chipset=mav24，含义仅是22G100 ABM/BBUpdater软件接口和固件系列。/baseband仍为qcom,cape-modem-pas、实际X65和PAS4资源，不伪装Apple物理芯片。对真实MSU报告里的96字符命名空间创建仅含Mav24目录alias的OS视图，PID1在launchd前以只读bindfs union覆盖/private/preboot；立即检查既有arm64e cache和目标Info.plist均可见，否则卸载这层视图以恢复原SystemOS。没有编造票据/manifest摘要或替换实际Pong固件。

## 用户明确要求的检查跳过

准确22G100 CoreRepairCore UUID14199c4f-8087-3dc3-979e-cdb2e0ee11eb，实际CRBasebandStatus.isComponentFailed ABI为B16@0:8。独立库仅作用Preferences/SpringBoard/mobilerepaird，且必须有root-owned、不可组/他人写的明确Pong策略marker。只将此Apple物理部件故障谓词视为不适用；不改copyComponentStatus枚举、证书、校准、SIM状态、NAS/CS/PS附着或移动数据结果。未知镜像和方法签名不匹配时不安装。去除marker和注入规则即可恢复原检查。

文档的21H461 postponement补丁针对Internet上下文，当前未证实已走到此阶段；本轮未复制其偏移，也未绕过真实网络/安全状态。维修健康历史没有删除。

## 保留与验收

保留用户确认的Glyph全亮、128GB Data、Wi-Fi、GPU、USB配对和音频偏好。只改本轮OS bands与ADT，复用已编译223内核及原生绑定。不启用普通自动重启；panic回REC保留。主机编译和设备结果分别记录，不开PR/不推送。
