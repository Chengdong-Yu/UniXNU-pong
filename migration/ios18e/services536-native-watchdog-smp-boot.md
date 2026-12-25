# services531-536: native audit, QMI compile qualification, IOWatchdog conformance, 8-CPU audit, boot latency, and live soak

This milestone covers `services531` through `services536` on Nothing Phone (2) (`Pong`, `SM8475`, serial `dd72e429`) running unmodified `iPhone17,2` `22G100` (`iOS 18.6.2`, `arm64e`) OS and SystemOS volumes alongside owned native drivers and bootstrap runtime.

## Userland Native Audit and Cellular/IMS Compile Qualification

- `userland/` native audit (`/Volumes/PongDev/logs/pong/services531/userland-native-audit.json`): audited `81` files under `userland/`, confirming zero `DYLD_INSERT_LIBRARIES` / process injection paths, zero instruction/page rewrites, zero stock Apple file/job/cache/preference mutations (`vestigial_var_present = false`, `forbidden_injection_or_swizzle_hits = {}`), and owned allowlist payloads only (`/pong/init`, `/pong/firmware/{adsp.mbn,qca6490.pwf}`, `/Library/Audio/Plug-Ins/HAL/PongNativeAudio.driver`, `/System/Library/Extensions/PongAdrenoMetal.bundle`).
- Cellular/IMS compile qualification (`/Volumes/PongDev/build/services533/native-qmi`): `scripts/build-pong-native-qmi18e.py` generated MIG user stubs (`PongIpConfigurationUser`, `PongDynamicStoreUser`) and compiled all `31` `userland/cellular/*.mm` components (`35` build commands, `-Wall -Wextra -Werror`, `arm64e`, exit `0`) into `libPongNativeQmi.a` and `libPongNativeQmi.dylib`. By design (`build-report.json`), these components remain compile-qualified only (`activated = false`, `service_registered = false`, `device_opened = false`, `deployed = false`, `device_qualified = false`).

## Watchdogd Disassembly and Native `PongWatchdog` Conformance

Live `services533` boot entered unmodified `/sbin/launchd` (`UUID: 82523A51-9032-32CF-B8C2-5CA7A3410C64`), initialized Adreno 730 Vulkan-backed Metal and display scanout, QCA6490 Wi-Fi (`en0`), TFA9873 audio, and Goodix `BERLIN` touch, then panicked ~22s into `launchd` (`watchdogd[213] exited -- exit reason namespace 2 subcode 0x5`, `SIGTRAP`).

Disassembly and `dyld_info -fixups` inspection of unmodified `22G100` `/usr/libexec/watchdogd` showed two sequential native kernel/IORegistry contracts:

1. `connect_to_kext()` (`0x100005108` -> `0x10000c0f0`): looks up `IOServiceMatching("IOWatchdog")`, opens user client `type = 1`, and calls selector `0` (`kIOWatchdogDaemonCheckEnabled`). When `CheckEnabled` returns `0` under `wdt=-1`, `watchdogd` takes the disabled-monitoring path (`0x100007b98 -> 0x100007cd4`) and exits cleanly (`exit(0)`, allowed by `com.apple.watchdogd.plist` `KeepAlive = { SuccessfulExit: False }`, preventing `_PanicOnCrash = { PanicOnConsecutiveCrash: True }`).
2. `IOPMUPrimary` Customer contract (`0x10000b524` / `0x10000b288` -> `0x10000bc80`, `0x10000258c`): on Customer `22G100` builds, `os_variant_has_internal_diagnostics("com.apple.watchdogd")` returns `0`, bypassing both `-wdt_no_pmu` and EDT `no-pmu`. `watchdogd` then queries `IOServiceMatching("IOService")` with `IOPropertyMatch` containing constant dictionary `0x100015D90` = `{ "IOPMUPrimary": NSConstantIntegerNumber(1) }` (`OSNumber`, NOT `OSBoolean`), asserts a non-null service (`0x10000b2f8`), and later calls `IORegistryEntrySetCFProperty(gPMUService, CFSTR("IOPMUBootStage"), @(0xff))` before `sleep(2)` and `exit(0)`.

Implementation in `kits/PongPlatform24/watchdog/PongWatchdog.cpp`:
- Subclasses `IOService`, overrides `getMetaClass()` to return `OSMetaClass::getMetaClassWithName("IOWatchdog")` once published (matching `AppleARMWatchdogTimer`'s existing loaded metaclass without duplicate registration), and starts lazily from `PongPower::pong_power_start_optional()` via `late_init(..., 'PongWatchdogStaticInit')` in `scripts/build-pong-power-native.py`.
- Publishes `NativeSandboxGrantProcess = "watchdogd"` (honored by `native_sandbox_grant()` in `IOUserClient.cpp` for `is_io_service_open_extended` and `is_io_registry_entry_set_properties`), `IOPMUPrimary = OSNumber(1, 32)` (matching `OSNumber::isEqualTo`), and `IOPMUBootStage = 0`.
- Implements `PongWatchdogUserClient` (`type = 1`, administrator or `com.apple.private.iowatchdog.user-access` entitlement, `kPongWatchdogDaemonCheckEnabled -> 0` under `wdt=-1`) and `PongWatchdog::setProperties()` updating `IOPMUBootStage`.
- Boot args in `scripts/build-pong-ios18e-boot.py` keep `wdt=-1` and drop Customer-ignored `-wdt_no_pmu`.

## 8-CPU SMP Enablement & Userland Callability Audit

- Source audit across `xnu-11417.140.69` confirmed `MAX_CPUS = 8` (`MAX_CPU_CLUSTERS = 1`), `machine_conf()` setting `machine_info.{max_cpus, physical_cpu_max, logical_cpu_max} = 8` before `commpage_populate()`, `_COMM_PAGE_NCPUS` / `_COMM_PAGE_ACTIVE_CPUS` / `_COMM_PAGE_PHYSICAL_CPUS` / `_COMM_PAGE_LOGICAL_CPUS` populated with `8`, and `sched_prim.c` `pong_cpu_preferred_idle_mask` dispatching across all 8 cores (`X2` CPU 7 -> `A710` CPUs 4-6 -> `A510` CPUs 0-3).
- Added live kernel probe `pong_cpu_log_availability()` in `patches/xnu-ios18e/zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz-pong-cpu-availability-audit.patch` invoked from `drivers/ArmCpu/ArmCpu.cpp` after `ml_cpu_init_completed()`.
- Verified live in `pstore534/console-ramoops-0` and `pstore535/console-ramoops-0`:
  `Pong CPU audit: real=8 avail=8 user_avail=8 phys=8/8 log=8/8 online=8 rec_mask=0xff avail_mask=0xff commpage(ncpus=8 active=8 phys=8 log=8 clusters=1)`.

## Boot Speed Fixes

- Reduced initial delay in `drivers/ArmCpu/PongCpuPolicy.h` from `IOSleep(3000)` to `IOSleep(50)` so EPSS CPU domains (`1.8048 / 2.4960 / 2.9952 GHz`) and shared L3 (`1.7088 GHz`) scale up immediately after `ArmCpu::start()`.
- Removed per-file `fsync` in `copy_absent()` and replaced with a single batched `SYS_sync` in `userland/bootstrap18.c`.
- Verified in `pstore534/console-ramoops-0`: `/pong/init` -> `/sbin/launchd` completed in `< 1s`, and `launchd` early boot tasks finished in `0.90s` (`12:30:55.068082` -> `12:30:55.971421`).

## Live `services536` Boot & Soak Verification

- Built full `arm64e` DEVELOPMENT kernel (`build-result.json` `returncode = 0`) and packaged `pong-xnu-initial.img` (`mapping_complete = true`, `missing = {}`).
- Booted `dd72e429` via `fastboot boot` at `2026-11-17T21:13:42Z` (`Booting OKAY` at `21:13:55Z`, `12.926s`) and monitored across three checkpoints through `21:16:58Z` (`> 196s` elapsed; `/Volumes/PongDev/logs/pong/services536/{usb-ioreg-snapshot.txt,host-observation.json}`).
- Result: `automatic_REC_observed = false`; the device did not panic or return to Android Recovery across `> 196s` (resolving the ~76–84s `watchdogd` panics seen in `services533`, `services534`, and `services535`).
- Scope limits: USB gadget `0x12a8` / `usbmuxd` did not enumerate on macOS `IOUSB` on this fresh unencrypted Data boot (`native_syslog_captured_bytes = 0`), leaving `syslog_relay` unreachable and post-`watchdogd` internal userland state uninspected while the booted device remains untouched.
