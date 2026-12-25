# 22G100 蜂窝入口与原生 QMUX 接口

## 本轮改动

22G100 的 MobileGestalt 生成型蜂窝能力 getter 直接进入缓存内描述符读取器，绕过公开 MGGetBoolAnswer。对原生 UUID `21b225d3-4a7c-3da2-ab58-3eacee682f99` 核对五个12字节 leaf 后，仅在 Preferences 进程确认实际 `qcom,cape-modem-pas` 设备树节点存在时恢复 CellularData、CellularTelephony、ContainsCellularRadio、HasBaseband 和 Telephony 的物理能力。保留未知问题的原始导入绑定及 PAC trampoline；不再引入 RTLD_NEXT 递归。没有修改 SIM、运营商、激活或联网结果。

`PongBasebandService` 复用 UniXNU/QcomBaseband（HoshinoYumeka/chiba233）的公开 QMUX/QRTR 协议，连接现有 MPSS 所属线程。仅发布由真实传输支持的 qmux1/qmux2 AppleBasebandPCIInterface；使用22G100已核对的方法0/1/2/3/6/7、三字异步引用和64KiB边界。同步读取有30秒截止时间，异步内存 prepare/complete 配对；1024帧接收队列、64帧发送队列，GLINK忙时保留实际请求，DEL_CLIENT 被接受且旧请求退役后才允许复用端口。断链取消读取，真实回复同时核对 node 和 port。用户客户端要求实际原生基带访问 entitlement 或管理员权限，保留原生沙箱。

基带元类注册独立于 USB/音频；可选失败不会撤销已工作接口。没有移植 Coachz 的 PBL/SAHARA 成功模拟、固定芯片身份或空的 PDP 服务。

## 主机及安装

编译、原生绑定闭包与安装结果写入 PongDev 的 services220 日志。系统只写入6个变更 band、48MiB；保留128GB Data、原生配对、Wi-Fi、音频设置和用户关闭锁屏音效的偏好。

## 设备资格

待本轮临时启动日志补充。此前真实 MPSS 有43个稳定 QRTR 服务及 DMS/UIM 回复，但 operating mode=5、NAS 查询错误74；这不是已经注册网络。当前新增的是原生 QMUX 控制通道，完整22G100 ABM启动交互及 IPA5.1/GSI3.0 数据通路仍需接入。不得把硬件能力值或设置入口当作已联网证据。
