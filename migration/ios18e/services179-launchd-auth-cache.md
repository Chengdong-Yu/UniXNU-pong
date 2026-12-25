# 原生22G100 launchd 与共享缓存子页

services178 的 APFS 三卷挂载和 arm64e 静态 init 已成功。后续故障不是加载 launchd 文件失败：PID1 在原生 dyld 中执行 AUTDA 时收到 SIGBUS，退出引发真实 initproc panic。

从 REC 仅读取约8MiB内的必要 APFS 元数据、core Mach-O 头部、线程状态及选定页，未复制4GB core。实际线程 PC0x100ad5d20，ESR0x72000002，待认证对象位于0x204d17c10。寄存器值0x869e6afc72af07c0与同版共享缓存中的原始 v5 链式编码相同，尚未重定位；该编码的目标应为0x204d187c0，地址混淆0x9abf，DA密钥。

当前 native cache 的 v5 slide page_size 为16384，而内核页4096。旧 pager 以 slide page_size 复制物理页、直接调用整页 walker；没有导入上游 arm64e 配置的 native-4k-shared-region-slide 实现。它可能越过4KiB目标页，并从错误子页起点解释链。

移植上游实现到 Darwin24：每次只复制一个真实内核页；按原始16KiB页的链起点查询、缓存子页入口；需要时只读取未重定位的前置源页；在真实子页用户地址上混合 discriminator，并使用现有原生 PAC key 签名。适配公开 vm_fault_page 参数，不引入 Darwin26/SPTM 调用。保留原始代码签名、PAC、边界和页错误检查；失败返回真实 pager 错误。

用户态另外恢复 init 原有 var.skel 协议。此前 native 准备流程只复制运行时的少量偏好种子，遗漏 manifest。现在从22G100 restore APFS读取所有者/权限，复制同版小型资源及通用目录，生成248条记录。已有 Data 文件采用 init 原有 O_EXCL 规则保留，不导入22H374 Apple偏移、旧iPad展示/壁纸转换或全局dyld拦截。

系统部署先保存 REC 的当前 guest OS，再记录本机修改的 sparsebundle bands；新增 native22G100 增量安装器仅写 OS changed bands，保留 SystemOS、128GB Data、窗口目录和 boot 分区。

主机编译和临时启动结果与设备运行结果分别记录；本条故障定位不代表已进入桌面。

上游依据：[arm64e配置](https://unixnu.com/zh/porting/arm64e)，core ed8c356 的 patches/xnu-12377/native-4k-shared-region-slide.patch。

## 主机构建与部署

完整DEVELOPMENT arm64e内核编译成功，27个原生组件导入未解析0，实际页变量重新派生。22G100用户态目录清单已部署，OS仅写5个bands/40MiB，SystemOS和128GB Data保留。services179 Fastboot临时启动Sending2.787s、Booting10.126s均OKAY；设备结果单独读取USB日志。

## 设备结果

179实际越过原始编码问题，Data manifest正常读取且seed-errors=0，v5指针已重定位到正确地址。仍在同一AUTDA上SIGBUS，core表明地址尚未签名；进一步发现原生默认JOP身份仍为0，见services180记录。179不能标记为已启动桌面。
