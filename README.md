# UniXNU-pong

**简体中文**

Nothing Phone (2)（Pong / SM8475）的UniXNU macOS 27.3构建
[UniXNU](https://github.com/UniXNU/UniXNU) · [uefi-pong](https://github.com/Chengdong-Yu/uefi-pong)

## 硬件进度

| 硬件 | 进度 |
| --- | --- |
| 内存 | 约10.4G可用内存，我没适配8GB内存表要用的提个issues/PR |
| 亮度 | 1080×2412@120Hz 支持旋转|
| GPU | Adreno730 NativeMetal  |
| 触摸 / 按键 | 正常工作 |
| UFS | 正常工作 |
| Wi-Fi | WPA2和5GHz工作，懒得修WPA3了 |
| USB | xHCI主机模式/CDC串口，没人知道这个串口怎么用除了溜溜梅 |
| 音频 / 麦克风 | 能跑 |
| 电池 / 电源 | 已接入macOS电池，功能正常 |
| Glyph | 正在用Rust重写勿扰... |
| 基带 / 蜂窝数据 | 正在用Rust重写勿扰... |

## 构建

我猜你不想看溜溜梅写的教程，把仓库扔给你的LLM然后告诉他去看UniXNU Linux构建链或者用macOS Xcode给你编译出来可用的macOS镜像+内核启动镜像，告诉他所需的固件等从手机上面拉取就行

## Cellular Submodule

Generic cellular-over-Ethernet support (kernel `IOEthernetController`, `cellulard` daemon, dual-stack IPv4/IPv6 QMI dial-up, and Rust `cellctl` CLI) is maintained as a submodule at [`cellular/`](https://github.com/Chengdong-Yu/UniXNU-Cellular):

```sh
git submodule update --init --recursive cellular
```
