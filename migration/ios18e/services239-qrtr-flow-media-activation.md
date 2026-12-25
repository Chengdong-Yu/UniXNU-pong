# QRTR流控、BSP订阅与原生媒体服务

238审核确认：QMI203发送/155接收、CommCenter四段无SIGTRAP，但实际MPSS在dcvs_log出现BADVA0的固件异常后撤销43服务。没有插SIM是用户确认的状态，不把NoSIM当SIM硬件故障。此异常根因仍未完全证明。

## 239修复

1. QRTR按Linux公开协议补每目标node/port发送credit，low5请求confirm/high10暂停；仅在真实GLINK成功接受后计数。匹配实际RESUME应答后恢复，不用计时器伪造credit。修正原先反向RESUME错填source的缺陷：body必须填原消息destination/APPS端点，头返回原modem source/client，非控制端口RESUME也必须可被接收。GLINK已有确认保留/重试继续使用。单个阻塞端点按原端点FIFO旋转到队尾，其余端点可继续，避免整个冷启动被一个QMI服务拖住。
2. BSP b00c订阅真正注册并发送本软件桥的启动状态；Pong不执行Apple固件、没有Apple activation-ticket gate，但不编造Apple认证或SIM/网络结果。服务provision保持Unknown，不拿桥已启动冒充运营商套餐开通；卡槽无SIM-lock策略与实际有卡分开。仅观察成功匹配UIM的EF_ICCID/IMSI读取，将真实卡数据转换BCD后加入指示；未插卡不添加这些字段，offline和卡状态变化撤销缓存。
3. 原版22G100 Image/VideoConversion bundle的XPCService本来就是false，后台对应真实launchd Mach服务。保留原版bundle，恢复同版canonical/cache jobs；补现有NSXPC Mach连接适配的CommCenter、maild、icloudmailagent、assistantd、audiomxd范围。没有虚构XPC bundle或endpoint。
4. appplaceholdersyncd/replicatord加入现有原生容器边界适配，只可为当前UID拥有的真实Data目录申请内核文件租约；不返回伪造token，不跳过vnode授权。
5. 冷启动注入规则总长度1438bytes（2048上限、ElleKit前），已保留其他所有适配规则。

## 启动策略与保留项

用户最新要求“修复并启动，不要自动重启”。239显式pong_panic_rec0、pong_capture_seconds0，主机观察脚本无return-rec步骤；普通/定时/panic不自动重启，USB显式重启命令仍可用。最终留iOS运行，不更新为REC的旧目标。源内核/27组件原生闭包和匹配命名空间单独记录，OS只写changed bands，保留Data128、IMEI、物理SIM能力、Glyph、WiFi、GPU、常规音频及用户偏好。

不跑benchmark/镜像hash/readback。无PR/push。IPA5.1/GSI3.0完整DMA、初始化QMI以及WDS/PDP仍待真实接入；本轮不宣称蜂窝数据已可用或dcvs_log根因已解决。
