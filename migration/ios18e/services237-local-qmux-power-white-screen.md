# 本地QMUX电源握手与白屏后端修复

236保留的真实断言给出QMIControl.cpp:442，`isInternalError(response.getError()) is not true`。早期真实CTL头显示Sync0x27、SetPowerSaveMode0x2a和随后大量GetClientID0x22。Pong桥将0x2a直接返回NotSupported94；上游QcomBaseband对本地QMUX电源协议保留了awake语义，Pong原生桥缺此接线。

237实现有界0x2a TLV1/u32解析：mode0对当前真正在线且从未挂起的QMUX传输是幂等awake，成功应答不改变物理射频。非零sleep请求返回真实DeviceUnsupported25，不假装DSP已经低功耗；0x2b读取此软件传输实际awake0。未知控制与SIM/NAS/WDS仍保留原生/真实错误。与本机ADSP、USB、RPMh共用资源无新电源操作。

本次仅编译新源内核、重新生成原生绑定和临时镜像，保留已安装236用户态；不会用旧主机APFS元数据覆盖本轮guest修改。固件命名空间由已安装的late current-chosen helper在真实launchd可用后恢复，保留native dyld缓存可见性和失败回退。若命名空间/CommCenter仍失败，按实际日志继续修，不宣称设置、电话或移动数据已经可用。

保留物理SIM能力（真实查询SIM1/eSIM-only0）、15位实际IMEI、通道家族匹配、USB配对、128GB Data与用户偏好。本轮自动临时启动、4段抓取后回实际REC。无PR/push。
