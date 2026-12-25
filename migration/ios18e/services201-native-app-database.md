# services201：原生系统应用目录重建与完整安装

200已经实际退役39个无主程序占位目录，LS接受旧URL注销，但新进程/重启后仍190有效、39拒绝。单独registerApplication URL不足以修复原生安装状态。

参考ProcursusTeam/uikittools-ng的lsrebuild/uicache原生接口和scopedentitlements：
<https://github.com/ProcursusTeam/uikittools-ng/blob/main/lsrebuild.m>
<https://github.com/ProcursusTeam/uikittools-ng/blob/main/uicache.plist>

当实际系统应用proxy缺失、无效、占位、demoted或URL不存在时，helper调用当前运行时ABI检查通过的_LSPrivateRebuildApplicationDatabasesForSystemApps:internal:user:，只重建系统/内部目录，不重建user目录。补齐对应rebuild、registration与notification权限，没有shutdown/deletion/testing权限。成功后恰好exec一次同helper重新打开原生数据库，避免复用重建前proxy缓存；完整目录正常时不每次启动强制重建。

仍未完成的完整builtin允许真实installApplication:withOptions:error:使用已有同版签名全包。仅据实际appState、真实可执行文件与bundleURL判断完成，保留安装NSError，不直接写isInstalled、迁移成功或伪造签名/收据。重试之间运行native runloop处理数据库失效通知。保留所有199/200迁移、轻量UI、共享IPCC、音频/USB/GPU与Data修复，不再次清Data。仅变更OSband、无PR/push。

主机阶段：新helper按22G100/arm64e构建签名，3个OSband/24MiB已写入；复用已实机运行的199共享IPCC内核并重建201启动容器。Data/SystemOS未改写。原生数据库重建返回成功后只exec一次新进程，正常完整目录不重复强制重建。等待实际native安装状态，不能以目录重建请求接受代替完整安装验收。

201实机结果：Fastboot Sending2.707s/Booting10.177s成功。原生系统/内部目录重建返回1，重新打开数据库后的真实核对为valid229、repaired0、pending_native_install0、refused0，任务正常退出0；没有使用安装fallback或伪造installed标记。170秒主队列metadata_complete=1，16窗口中8个实际可见；采集窗口没有kernelpanic，最后CDC仍枚举，未发送重启命令。换壁纸后的手势/按键交互和扬声器可听性需单独实机反馈，不能仅由这些日志推断全部验收。基带仅共享IPCC/doorbell接线和现有ADSP输出已验证，MPSS/rmtfs/IPA5.1/ABM尚未上线。


## 后续设备反馈与证据

用户反馈201桌面应用几乎消失，不能把229项LS代理有效当作桌面图标可见。202读取真实IconState，dock只剩电话，应用页只剩设置、Image Playground、Vision Pro和Sileo；其余条目主要是小组件。41个完整同版restore包仍在系统中，原占位图标被SpringBoard移除后没有自动补回。202采用有备份的一次性图标布局恢复，保留原布局及所有应用数据。
