# 原生默认PAC身份与旧用户态修补迁移

services179 实机 Data清单已读取，seed-errors=0。新的4KiB v5处理把原始链式编码转换成正确目标地址，但PID1仍在dyld的AUTDA上SIGBUS。新core的待认证值为0x20d16c7c0，已是正确的用户地址，区别于178的原始0x869e6afc72af07c0编码；这证明分段重定位已执行，同时暴露了下一处签名缺项。

公开Darwin24的machine_routines_apple.c仅在VMAPPLE路径返回有效默认JOP身份；其他平台默认0。native PAC补丁此前只初始化了每核实际五组硬件密钥和key切换接口，遗漏此软件身份。默认shared_region_id为空时，shared_region_key_alloc选择ml_default_jop_pid；0让v3/v5共享缓存pager明确跳过签名。原生AUTDA仍正常检查并失败。

为HAS_NATIVE_PAC补上默认JOP/ROP共同身份1。它只是共用硬件密钥集合的软件标识，绝不是伪造密钥/签名。实际签名仍由每核PAC指令和已初始化的硬件寄存器执行，非arm64e进程原有策略、VMAPPLE分支和认证失败检查保留。没有将AUTDA/NOP、没有关闭SCTLR认证位，也没有把SIGBUS或PID1panic改成成功。

## 用户态迁移范围

此前iPadOS18的通用修补已按目标迁移：

| 机制 | 22G100处理 |
| --- | --- |
| 静态init、Data及容器目录 | 原生arm64e重编译；同版248条APFS权限/资源清单；已有128GB Data保留 |
| launchd cache与persona初始化 | 同版原始__config结构化任务适配；RequireSuccess和AllowCrash语义保留 |
| 系统job cache、Cryptex与原生电话目录 | 22G100实际服务与命名空间；原生iPhone应用、资源和job保留 |
| 容器、LaunchServices、系统组路径 | 通用API适配仍在native UI，未以旧Apple地址套用 |
| Wi-Fi、亮度、按键、电池、音频及USB | 保留已重编译arm64e的Pong实际后端、独立软件桥和原生服务注册 |
| 软件KeyStore/AES与rootful环境 | 保留原驱动、封装格式、真实凭据及已安装软件包 |
| Metal/Turnip/Rust桥 | 同版600字节设备接口和原生PAC边界；A730真实固件/地址保留 |
| iPad转手机、旧壁纸schema、旧Settings/Safari指令 | 原生phone资源替代；旧22H374指令偏移不进入22G100 |
| APFS和共享缓存 | 正确动态页常量导入、三卷挂载、4KiB分段v5、原生默认签名身份 |

复用用户态修补不能修正dyld首次共享缓存认证之前的内核签名缺项。本轮先修复其真实前置条件，再依据后续原生服务日志处理新的版本差异。锁屏音效关闭偏好仍保留。

本轮仅修改kernel/boot，已部署的179同版用户态与Data清单继续使用。主机构建、Fastboot和实际运行结果分开记录；不发布PR或修改workflow。

设备结果：180已实际进入原生launchd hello及启动任务，默认PAC身份缺项已越过。persona和cache-loader子进程在Objective-C metadata读入时SIGBUS，关键cache-loader退出引起panic；181根据实际core修复38/39位VA不兼容，未跳过关键服务。用户确认REC由其手动进入，USB命令只有发送记录，未能确认复位。
