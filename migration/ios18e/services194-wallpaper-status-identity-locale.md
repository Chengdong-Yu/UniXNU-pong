# services194：原生22G100壁纸、状态栏与默认偏好

本轮只改运行时，复用services193内核和services191 Metal，保留Data、Wi-Fi、USB配对、音频、HID和亮度。无PR或远程上传。

此前services52/53的有效办法是选择真实1080手机status provider，而非隐藏整个状态栏。原生22G100因版本保护跳过了该旧实现。本轮重新解析当前UIKitCore/SystemStatusUI的符号、UUID和入口，适配原生PAC prologue、raw BR目标和signed trampoline。仅作用于Pong实际1080×2412、scale3屏幕；fallback重新走native reset/prepare，时间、电池和状态数据保持原生。没有复制22H374可执行偏移，也没有将小fallback对象原地改成大provider。

backboardd的当前QuartzCore IOMFB格式查询适配为真实scanout支持的8-bit BGRA，保留GPU renderer、fence和正常呈现。PosterBoard恢复真实单用户目录/未加密APFS保护属性适配，保留权限、可达性、原生schema/migration。22H374专属数据库option1→8创建策略没有用于本机系统。

Settings独立原生方法适配显示iPhone 16 Pro Max、MYW33LL/A、A3084和已有持久软件SN；不注入旧iPad图标/电话查询策略，不改变实际USB/SoC UniqueDeviceID或配对身份。软件SN不是Apple出厂证明。

实际Data此前语言为en/en_US、时区US/Pacific。新root-owned有界helper在launchd前一次性合并zh-Hans-CN、zh_CN、Asia/Singapore，原子写偏好和localtime后提交版本marker。保留其他偏好及用户lock-audio=false，成功后不再覆盖用户新选择。失败不阻塞正常启动。

构建：22G100 arm64e UI、static init、独立locale helper和有限UI observer编译签名成功；未跑测试、benchmark、镜像hash或回读比较。OS基线先从静止REC同步，再只写变化band。设备结果另记，编译/传输成功不代表可见显示已修复。

## 实际194结果

32MiB OS变化band安装、临时Sending2.691s/Booting10.174s成功。pstore确认当前UIKit/SystemStatusUI provider入口/prepare及nativeBGRA入口实际执行；PosterBoard进入真实未加密Data属性分支。locale helper在launchd前读尚未准备好的kern.osversion，exit2；195已改查挂载restore版本。194捕获PosterBoard fatal6MB上限及ReportMemoryException退出时pmap回收preemption timeout。不能以入口安装日志声称壁纸可见或整个界面修复；195/196分别继续修偏好和有界回收。
