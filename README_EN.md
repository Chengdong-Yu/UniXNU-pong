# UniXNU-pong

[简体中文](README.md) | **English**

Native **iOS18.6.2 /22G100 / arm64e** for Nothing Phone (2), Pong/SM8475. Selected presentation/resources: iPhone 15 Pro Max, iPhone16,2/D84AP, with same-build D84 UI resources and Mav23 ABM inputs. Qualified native code ABI donor: iPhone17,2/D94AP; Darwin24/XNU11417.140.69, native4KiB pages andPAC. The former18.7.10 arm64 target is retired from the current build; historical source remains in Git history.

[UniXNU](https://github.com/UniXNU/UniXNU) · [Pong UEFI](https://github.com/Chengdong-Yu/uefi-pong) · [Native build guide](kits/PongPlatform24/NATIVE_IOS18E.md) · [Porting record](porting.toml)

## Hardware progress

| Area | Configuration and device evidence |
| --- | --- |
| CPU / memory | X2 +3×A710 +4×A510, eight CPUs, PSCI/GICv3,19.2MHz timer, native4KiB pages;12GiB physical, about9728MiB managed; native22G100 arm64e/PAC boot confirmed |
| Display / brightness |1080×2412, stride4320; desktop output and native brightness slider work;120Hz requested, actual frame rate varies with load |
| GPU / Metal | A730 Pong firmware, Turnip, GMEM, Metal and hardware scanout; independent per-process GPU VA; slow frames and some WebKit/wallpaper paths remain under development |
| Touch / buttons | Goodix Berlin-D interrupt wakeup, native HID gestures, power and volume buttons connected; full suspend/resume incomplete |
| UFS / APFS | Native boot and writable Data at`/private/var`; device Data expanded to128GB; changed-part system updates |
| Wi-Fi | Pong QCA6490/ath11k, PCIe/SMMU and native system integration; scanning and association confirmed |
| USB | SM8475 DWC3/eUSB2 at480Mbps; CDC logs, native Finder pairing/session and AFC transfer confirmed |
| Audio | ADSP/AudioReach, two TFA9873 amplifiers, nativeIOAudio2 and volume; media/system playback observed; lock recovery and some ringtone paths still incomplete |
| Battery / power | Native capacity, voltage/current, cycles and external-power state connected; complete charging/suspend policy still incomplete |
| Glyph | AW20036 LEDs confirmed working, including boot lighting |
| Files / apps | Native phone apps, keyboard and actual FileProvider containers connected; preview/converter paths still being repaired |
| Cellular | Real X65 firmware, GLINK/QRTR/QMI, SIM/IMEI, IPA5.1/GSI3.0 initialization, WAN rings and PDP wiring; rule reception in progress, network registration and real mobile IP traffic not yet qualified |


Host compilation, service publication and actual hardware qualification are recorded separately. PhysicalIPA initialization and modem rule reception now complete; native update state, network registration and mobileIP traffic still need qualification. Some GPU, browser/wallpaper, preview and audio-resume paths remain incomplete.

## Driver repositories

Every board driver under `drivers/` is a submodule of its own Chengdong-Yu repository, the same layout [UniXNU-sheng](https://github.com/UniXNU/UniXNU-sheng) uses. Path names are unchanged so the build scripts and the drivers' relative `#include`s keep working.

| Path | Repository | Hardware |
| --- | --- | --- |
| `drivers/ArmCpu` | [pong-arm-cpu](https://github.com/Chengdong-Yu/pong-arm-cpu) | SM8475 GICv3 + ARM generic timer, PSCI secondaries; Pong variant of upstream [ArmCpu](https://github.com/UniXNU/ArmCpu) |
| `drivers/ArmDTPlatform` | [pong-arm-dt-platform](https://github.com/Chengdong-Yu/pong-arm-dt-platform) | Apple-format DT platform expert (`/chosen`/`/cpus`/`/arm-io`); Pong variant of upstream [ArmDTPlatform](https://github.com/UniXNU/ArmDTPlatform) |
| `drivers/NativeRamBlock` | [pong-ram-block](https://github.com/Chengdong-Yu/pong-ram-block) | RAM-backed Data volume (sparse seed + persistent overlay); Pong variant of upstream [RamBlock](https://github.com/UniXNU/RamBlock) |
| `drivers/DarwinBoot24` | [pong-darwin-boot24](https://github.com/Chengdong-Yu/pong-darwin-boot24) | Darwin 24 UEFI XNU loader + PONGFAT1; Darwin 24 variant of upstream [DarwinBoot](https://github.com/UniXNU/DarwinBoot) |
| `drivers/AdrenoMetal` | [pong-adreno-metal](https://github.com/Chengdong-Yu/pong-adreno-metal) | Adreno Metal frontend pinned at `c6d29ca`; upstream [AdrenoMetal](https://github.com/UniXNU/AdrenoMetal) |
| `drivers/NativeUfs` | [pong-ufs](https://github.com/Chengdong-Yu/pong-ufs) | SM8475 UFS host (`0x01d84000`), SID `0xe0`, SPI 265; SHNGROOT v1 three-window layout |
| `drivers/PongAdreno` | [pong-adreno](https://github.com/Chengdong-Yu/pong-adreno) | Adreno 730 GMU/CP/HFI/ZAP/SMMU/scanout (Cape GPUCC) |
| `drivers/PongMetal` | [pong-metal](https://github.com/Chengdong-Yu/pong-metal) | A730 Metal frontend for native22G100 with GOP scanout |
| `drivers/PongPower` | [pong-power](https://github.com/Chengdong-Yu/pong-power) | ADSP PAS1, dual TFA9873, WCD938x, NT37705 DCS backlight, battery |
| `drivers/PongUsb` | [pong-usb](https://github.com/Chengdong-Yu/pong-usb) | SM8475 DWC3/eUSB2 + NXP repeater, 32 KiB DMA / SID0 |
| `drivers/PongWifi` | [pong-wifi](https://github.com/Chengdong-Yu/pong-wifi) | QCA6490 over PCIe0 + MHI + ath11k, SID `0x1c01` |
| `drivers/PongBootCapture` | [pong-boot-capture](https://github.com/Chengdong-Yu/pong-boot-capture) | Explicit native restart and panic-to-REC via PMK8350 SID0 SDAM7100 |

The shared header `drivers/PongProbe.h` stays in this repository. Clone with `--recurse-submodules`, or run `git submodule update --init --recursive` afterwards.

## Build

Requires Python3.12, fullXcode/iPhoneOS SDK, dtc, selected Apple open sources, matching native22G100 ABI inputs, Pong firmware and actual volume layout. Private binaries, firmware andNV are local inputs.

```sh
git clone --recurse-submodules https://github.com/Chengdong-Yu/UniXNU-pong.git
cd UniXNU-pong
python3.12 kits/PongPlatform24/prepare-native-ios18e.py --check
cp local.toml.example local.toml
```

Follow the [native guide](kits/PongPlatform24/NATIVE_IOS18E.md) to compile the source kernel, regenerate native bindings/closure and package through`build-pong-ios18e-boot.py`. The old hosted arm64 image workflow is retired. Source/record checks run inActions; a complete native image requires matching local private inputs.

System updates read filesystem blocks on demand inREC and commit changed blocks only, without copying or backing up the fullOS. Preserve128GB Data and user files, use temporaryFastboot boot and leave ordinary reboot timers off.

Shared recipe names and source-cache directories may retain`ipados18`; they remain native build dependencies. Required Darwin24 patches moved into the native series. See the [cleanup scope](kits/PongPlatform24/NATIVE_CLEANUP.md). Personal audio and sound/music customization helpers are excluded.

Native sources now live directly at the repository root (`scripts/`, `userland/`, `patches/` and pinned driver submodules). Builds no longer export a second native-source tree. See [record302](migration/ios18e/services302-native-bootstrap-input-filesystem.md) for the bootstrap, physical input and native read-only APFS replacement. Real IMS registration is observed; it does not establish successful calls, SMS delivery, microphone capture or receiver call audio.
