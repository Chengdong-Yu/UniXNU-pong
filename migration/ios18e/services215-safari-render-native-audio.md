# 22G100：Safari分块渲染与系统软件音频

## 214后续实机证据

用户报告页面仍显示异常。新的USB日志记录Safari、WebContent、Networking和GPU进程启动；读取REC的CrashReporter后，最近两份GPU崩溃仍是213旧记录，没有得到214同一render-pass Arc崩溃的证据。不能把页面错误继续归因于已捕获的旧SIGSEGV，也不能把没有新崩溃当作页面渲染正确。

实际Metal pipeline journal未记录新的失败管线。浏览器仍被Pong插件全局`gmem,nocb`强制覆盖；UniXNU GPU文档给出的基线是`sysmem,nocb`，允许满足条件的未分配backing transient附件在GMEM里渲染。浏览器的导入、填充、分块与resolve应先沿用这个策略。

## Safari修复

- MobileSafari和WebKit进程使用上游SYSMEM基线；保留已接入的真实lazy transient GMEM路径、所有分块适用性检查和显式启动覆盖。其他进程的GMEM策略不变，Metal/Vulkan设备和硬件渲染未禁用。
- 保留214真实render-pass Texture/Buffer快照、异步编码、O3、release/fatLTO、PAC边界和原生shader cache。
- WebKit的ExtensionKit stderr未稳定进入console。将最多16条不同的真实Metal失败保存在原有pipeline journal旁；无逐帧成功日志、网址、截图或像素比对。

## 软件音频接入

“设置”此前已列入注入规则，但仅有dyld interpose不能覆盖同一缓存内的直接调用或dlsym返回的原生入口。22G100 AudioToolboxCore实际导出的AudioConverterNew、AudioConverterNewSpecific及iOS18新增加的AudioConverterNewWithOptions均已读取原生ABI。

- 对确切22G100 UUID及已核对的入口指令作限定COW适配；公共短veneer的相对分支正确重定位，完整入口的原PAC prologue保留。原实现通过独立trampoline调用，不重新进入软件选择器。
- 默认压缩音频到PCM选择实际枚举到的Apple软件decoder。显式非零Options（例如Unbuffered）、其他制造商和没有软件decoder的错误保留原生行为；加入线程局部选择重入保护。
- 软件音频策略应用于init明确选定的接收进程，避免“注入名单”和库内第二名单不一致。扩展至原版固件确认的Music、Podcasts、VoiceMemos、MobileTimer、MobileMail、MusicUIService、ClockAngel和MobilePhone；保留Preferences、tonelibraryd和原生音频/媒体服务。
- 不修改音量、PCM幅度、功放保护、亮度、触摸、Wi-Fi、RMTFS或用户关闭锁屏音效的设置。

## 构建与安装

复用已启动的214 arm64e内核/原生绑定与UEFI低地址RMTFS修复，构建配套O3/PAC Metal插件、软件音频库及init。更新前保存REC当前OS，仅安装改动band；Data/SystemOS不重置。临时启动、真实解码调用及网页结果单独追加，不以编译成功代替设备结果。不开PR/push。
