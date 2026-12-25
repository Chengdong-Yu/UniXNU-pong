# PongPlatform24

SM8475/Pong的原生Darwin24/22G100 arm64e聚合组件。当前入口为`build-kernel.py`，通过`prepare-native-ios18e.py`生成独立的本地原生源目录；完整fileset绑定和启动镜像使用原生专用工具。

[构建说明](NATIVE_IOS18E.md) · [遗留清理与保留依赖](NATIVE_CLEANUP.md)

私有ABI、固件和Apple二进制由本地配置提供。旧18.7.10 arm64目标与镜像打包流程不再使用。
