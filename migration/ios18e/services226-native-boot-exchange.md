# 22G100 BBUpdater 首阶段与已运行 MPSS 的兼容交互

## 前一版实际证据

用户确认225已越过蜂窝部件检查，设置仍无法启用蜂窝。REC的只读native path reporter证实Mav24 standalone与personalized两条实际路径的Info.plist均可见；pstore确认mobilerepaird和corerepaird的准确谓词修补已安装。新失败为BBUpdater error98：Failed querying chip information in the first stage；QMUX2已经原生打开，但还没有标准QMI收发。这些是启动桥接缺口，不能把蜂窝开关未开启归因于部件检查仍生效。

## 本轮实现

在实际PAS4认证、MPSS ready、QRTR服务存在后，除了真实QMUX两个通道，增加明确的软件兼容pbl/sahara通道。复用固定UniXNU/QcomBaseband公开SAHARA状态机，保留原作者和BSD许可证；该协议端点消费原生BBUpdater的启动文件交互，实际MPSS继续执行本机高通固件，不执行Apple镜像。原生Mav24软件profile chip取对应包Info.plist的0x002AF0E1；序列号使用此Pong实际SoC serial。二者不得用于替换实际X65/PAS或SIM/运营商身份。

PBL读寄存器仅实现已定义的软件profile与实际serial，未知寄存器和缺失的物理公钥hash返回Unsupported，不借用Apple证书或虚构校准。SendImage有64MiB上限、地址溢出/内存prepare边界，64KiB块消费用户实际提交的ELF；只有完整消费且实际MPSS仍ready时才记录兼容层接受，异步返回原生两字完成。Sahara HELLO仅在此接受后产生；图像数据不转交SCM/PAS。

原生QMUX协议不变，SIM/网络回复仍来自实际QRTR端点。不存在IPA5.1/GSI3.0收发或原生激活结果时不发布空PDP服务、不伪造成功。

## 验收及最终模式

此次按用户最新要求由主机自动临时启动，抓取4段45秒USB日志与modem snapshot，再通过已工作CDC命令重启REC，核对实际ADB recovery及读取pstore/健康记录。普通设备自动重启timer仍关闭，panic回REC保留。完成本轮后手机留REC。保留工作Glyph、128GBData、Wi-Fi、USB配对、GPU/音频和全部用户偏好。编译和设备结果分别记录，不开PR不推送。

## 226实机结果

Sending/BootingOKAY，4段45秒USB记录完成，主机CDC同步重启后ADB明确recovery，pstore成功拉取，设备最终REC已验证。原生首先打开sahara，但旧门槛要求PBL SendImage后才HELLO，导致sahara_state0、compatconsumed0并持续BBUpdater98；227依据实际首阶段顺序改为ready transport上打开即HELLO。完整蜂窝启用尚未达成。
