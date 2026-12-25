# 22G100：SSM/IPA时钟依赖与异步页表排空

## 基带

参考本机 NothingOSS c402fcdb 的 clk-rpmh.c、ipa_v3/ipa.c、ipa_i.h，以及UniXNU基带分层文档：

- 增加实际SMEM428中的`ipa`输出项，读取远端SMEM435同名项的bit0时钟查询。
- 从本机cmd-db解析IP0的原生8字节BCM辅助数据，以实际kHz单位计算IPA5.x的120MHz启动票据，通过既有共享RPMh所有者发送并等待ACK。BCM不是ARC电压等级，不使用ARC等级列表解释频率。
- 时钟查询响应仅报告真实保留的RPMh票据：bit0回应完成、bit1票据生效；它不表示GSI、IPA表或QMI INIT_COMPLETE已完成。
- 注册远端实际请求的SSM_RTR_MODEM_APPS通道及两个256字节接收intent。只解析收到的真实状态，保留不支持协议错误，不制造SsmApp安全模式响应、密钥或认证成功。
- SysMon将“已发送”与“远端已确认”分开，超时允许最多三次原生事务重试。没有ACK时不再永久当作已交付。

仍需完成签名IPA固件、独立DMA/SMMU所有权、GSI及IPA5.1表配置、INIT_DRIVER与22G100 ABM。不能将SSM通道打开或IP0 ACK称为蜂窝联网。

## GPU

旧实现持有全局设备锁，等待旧上下文缓存排空的真实CP fence。新实现首次提交排空后返回Busy，重试期间释放锁；仅观察到真实fence及CP/GX idle后切换TTBR和执行TLBSYNC。

排空期间禁止旧VM再次提交。普通BO调用和关闭流程在变更/释放旧VM之前轮询排空，等待时释放设备锁；真实DMA、页表和BO所有权不提前归还。100ms故障边界保留，未删除缓存维护、fence或错误处理。

构建与实机结果分别追加；无PR/push，未更改用户workflow。
