# UniXNU-pong

**简体中文**

Nothing Phone (2)（Pong / SM8475）的 UniXNU macOS 27.3（`26C5035r`）设备仓。
[UniXNU](https://github.com/UniXNU/UniXNU) · [uefi-pong](https://github.com/Chengdong-Yu/uefi-pong) · [ethernet-celluar-common](https://github.com/YouNiXNU/ethernet-celluar-common)

## 硬件状态

| 硬件 | 状态 |
| --- | --- |
| 内存 / CPU | 16 KiB CPU + 4 KiB GPU/SMMU 混合模式（约 10.4 GB 可用），动态调频与 prime core 正常 |
| 显示 / 亮度 | 1080×2412@120 Hz（DPU 8.1），HiDPI 与旋转、自动亮度及原彩显示（True Tone）可用 |
| GPU | Adreno 730 NativeMetal（`HW-VSC` / `GMEM` / `binning VS` / `direct SDS` / `bin-amble`） |
| 视频硬解 | QcomIris（Iris 2）硬件解码已接入 |
| 触控 / 按键 / 传感器 | Goodix 触控与按键正常，SLPI 光感等传感器已接入 |
| UFS | 读写与 WriteBooster 正常 |
| Wi-Fi / 蓝牙 | QCA6490 Wi-Fi 与蓝牙（自动重连/记忆）可用 |
| USB | xHCI 主机模式 / CDC 串口 / PD 快充握手可用 |
| 音频 / 麦克风 | 已接入 HAL（`PongAudio`） |
| 电池 / 电源 / Glyph | 电池信息与 AW20036 后盖灯带（PROLED 背光接口）已接入 |
| 基带 / 蜂窝数据 | 通过 `cellular/` 子模块（`YouNiXNU/ethernet-celluar-common`）以以太网方式接入，支持 IPv4/IPv6 双栈与 `cellctl` |
| 认证 / 兼容层 | `AppleKeyStoreState` 软 keybag、`SoftwareAES`、`FairPlayPager` 与 `ids`/`airdrop`/`music`/`corefp` 兼容运行库已接入 |

## 目录结构

```text
board.toml              # 板级构建、kernel_args、ADT 与补丁系列配置
configs/                # defconfig 与子系统配置清单
dts/                    # Pong 设备树源码
drivers/                # Pong / SM8475 驱动源码（含共享驱动）
kits/PongPlatform24/    # 输入、视频与 watchdog 平台适配层
package/                # 引导、显示、认证/keybag、存储、ALS 与 LaunchDaemons 胶水代码
patches/xnu-macos27/    # XNU 12377 补丁系列（unixnu-arm64e / sm8475 / sheng / pong）
scripts/                # 驱动归档构建脚本、公共路径/ABI 模块与离线准备工具
cellular/               # YouNiXNU/ethernet-celluar-common 子模块（AGPL-3.0-only）
migration/              # Format-2 SoC seed 与上游兼容补丁
```

## Cellular 子模块

```sh
git submodule update --init --recursive cellular
```

## 构建

通过 UniXNU 构建链（`unixnu kernel` / `payload` / `bootimg`）配合本仓库的 `board.toml`、`scripts/build-pong-macos-*.py` 及所需本地固件构建；本地私有配置（`local/`、`local.toml`、固件与构建产物）已通过 `.gitignore` 排除。
