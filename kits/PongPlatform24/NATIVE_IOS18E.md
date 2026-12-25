# Pong 原生 iOS 18.6.2 适配

目标为 Nothing Phone (2) / SM8475 / Adreno 730，用户态来自 iPhone17,2（D94AP）的 iOS 18.6.2 /22G100，内核为 Darwin24 / XNU11417.140.69 / arm64e，使用原生4KiB页面及PAC。

源码位于仓库根目录：`scripts/` 调用根目录 `userland/`、`patches/` 和 `drivers/`。所有驱动使用独立、固定提交的子模块；不再复制第二份源码覆盖层。已有根目录构建入口与 workflow 继续使用原生22G100配置。

用户定制音频、默认歌曲／充电音效及音乐导入脚本不随源码发布。通用硬件音频、系统内置铃声目录处理和软件解码保留。IPSW、Apple二进制、基带NV、私有固件和生成镜像均由使用者本地提供。

## 构建入口

```sh
python3.12 kits/PongPlatform24/prepare-native-ios18e.py \
  --check
cp local.toml.example local.toml
```

在 `local.toml` 设置完整Xcode、UniXNU核心、所选公开源、Pong私有固件以及本机输出位置。准备匹配22G100的kernelcache、SystemOS/OS、本机构建树、原生kext父类ABI及实际UFS布局。先阅读[原生迁移步骤](../../migration/ios18e/README.zh.md)；这些输入不能由旧版iPadOS偏移或固件替代。

```sh
python3.12 scripts/build-pong-ios18e.py \
  --tree /path/to/native-build/tree --out /path/to/native-build/kernel \
  --phase full --configuration DEVELOPMENT --chained --optimize-size \
  --native-inputs /path/to/native-abi-inputs \
  --kernelcache /path/to/22G100/kernelcache.decompressed \
  --unixnu /path/to/UniXNU \
  --adreno-firmware /path/to/pong/adreno730 \
  --volume-layout /path/to/volume-layout.json
```

编译后，用 `scripts/map-pong-fileset18e.py` 和 `scripts/plan-pong-fileset18e.py` 重新生成原生绑定及闭包，再运行 `scripts/build-pong-ios18e-boot.py`。用户态由 `userland/build-ipados18.py helper` 和 `userland/prepare-ios18e.py` 准备；文件名沿用历史入口，选定的本机配置决定22G100/arm64e目标。

系统更新使用REC按需块读取和原生文件系统写时复制，仅提交发生变化的块；不再运行整窗`sync-pong-os-for-update.py`或备份整个OS。保留已有Data与SystemOS。完成匹配的内核／用户态后采用临时 Fastboot 启动。

## 实机边界

桌面、Metal硬件渲染、Wi-Fi、亮度、触摸、音量键、UFS可写Data、USB/Finder配对和AFC传输、音频播放以及AW20036灯带已有实机证据。GPU慢帧、部分WebKit／壁纸路径、锁屏音频恢复、文件预览仍有待完善的场景。

基带具有真实PAS固件启动、GLINK/QRTR/QMI、SIM/IMEI、IPA5.1/GSI3.0命令和SRAM初始化、WAN环与PDP网卡接线。原厂规则安装、实际网络注册、WDS地址配置及双向IP收发已有实机记录，蜂窝专用HTTP200不经过Wi-Fi。真实IMS已注册；原生电话／短信、麦克风PCM与听筒通话路由尚未完成。参见[官方基带说明](https://unixnu.com/zh/porting/baseband)和本层的迁移记录。

按需更新入口为原生源码目录中的`sudo python3.12 scripts/update-pong-os-blocks.py --prepared /path/to/prepared --out /path/to/new-update --adb /path/to/adb --serial SERIAL --boot-adt /path/to/kernel.macho.adt`。可用`--runtime`显式选择仅包含本次待替换`/pong`文件的目录。输出目录必须全新；只保存修改块，写入成功后删除临时内容，不备份完整系统。

当前软件显示身份由 `configs/pong-phone-identity.json` 统一选择为 iPhone 15 Pro Max（iPhone16,2 / D84AP / A3108），同步 ADT、MobileGestalt、设置和USB。镜像/ABI供体记录保持真实，不将既有D94系统输入误记为D84恢复包。
