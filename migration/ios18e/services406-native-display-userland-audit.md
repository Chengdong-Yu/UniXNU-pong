# Native display, Wi-Fi registration and remaining userland migration

The user has held **installation and boot**, including after migration. The
phone remains in REC with services402 installed. Services403–406 are source
and host compilation work only. This is an interim audit: seven bootstrap
adapter rules remain; the complete migration has **not** finished.

## Native replacements compiled in services406

- The framebuffer accepts bounded, single-layer, fullscreen `RGhA`
  RGBA16F surfaces as well as BGRA. Scanout wire version3 carries the
  actual source format without changing the record sizes. The Metal
  presenter converts half-float samples to the panel's eight-bit SDR
  output using the upstream GopFramebuffer half-code tables and the
  existing real `scanout_convert` AIR kernel. Completion still requires
  the actual GPU fence. Refused or uncertain half-float work cannot enter
  the CPU BGRA path. Direct packed XR or multilayer half-float scanout is
  not implemented by this change.
- PongBacklight now publishes the marketing table, product luminance
  properties, calibration dictionary and `BrightnessMilliNits` contract
  used by Sheng's AppleARMBacklight implementation. Its 2/140/500 range
  describes the **software slider scale**, not measured Pong photometry.
  Original raw-brightness and native signed16.16 `brightness-nits`
  requests use the same asynchronous DCS owner, bounds and real readback.
- The actual, successfully attached `en0` publishes
  `IOInterfaceState=0x1` before IOKit matching. This is only the native
  DLIL-registered state, not radio power, association or IP readiness.
  Original configd/wifid own naming completion and user power policy.
- Native MCM lease classes and recipient credentials from403–405 replace
  the `lsd`, `installd`, `pkd` and backboardd directory-method substitutions.
  Those substitutions are deleted. The recipient still needs actual
  vnode/DAC access; no Apple sandbox token or container identity is forged.

References: [Sheng AppleARMBacklight](https://github.com/UniXNU/UniXNU-sheng/blob/1108068537d5396edb2c63b2f8c6f5b97b0a4bbc/package/AppleARMBacklight.cpp),
[native interface state definitions](https://github.com/apple-oss-distributions/IONetworkingFamily/blob/main/IONetworkInterface.h),
[native network stack registration](https://github.com/apple-oss-distributions/IONetworkingFamily/blob/main/IONetworkStack.cpp).

## Retired source and selection paths

The source/build/bootstrap/package/update paths for the ClockKit forced
SDR argument override are removed. The current runtime already implements
XR intermediate render formats; actual display qualification is pending.
The QuartzCore forced-BGRA and old software-compositor code, CoreBrightness
curve trampoline and telemetry-method replacement are also deleted.
backboardd is removed from the UI-library rule; its separate identity
adapter remains recorded below.

Keyboard preference seeding and the old `SBDisableAutoDim` preference
cleanup now run through the standalone NativeFeatureDefaults consumer.
It uses original CFPreferences/TextInput APIs, retains user modes and does
not replace a native method. Keyboard factory/glyph injection is a separate
unfinished item.

The following additional obsolete sources are deleted:

- `cached_bundle18.h`: inactive old Safari bundle lookup override. The
  native restore uses its real bundle resources.
- `wifi-bootstrap.c`: manual SystemConfiguration interface/namer state
  publication and external power request. Its build, job and full-host-copy
  staging CLI are removed.
- `sleepserver.m`: old iPad Sleep replacement. Its compile/copy requirements
  are removed; the selected phone restore's original Sleep daemon remains.

The fresh native preparer no longer requires the already-deleted
`phone-register` binary. Its real system-app registration helper remains.
Scheduled native cellular/IMS UI snapshots are removed. Physical event
processing, native callback ownership and bounded real error handling remain.

The changed-block updater retires exact known old files/jobs from both
canonical launch definitions and their launchd cache. It also rejects stale
runtime inputs **before REC filesystem I/O**. Reused component output
directories discard known retired products, so copying an old directory
cannot reintroduce a removed implementation. No updater was executed for406.

## Remaining process modifications: migration is incomplete

| Selected library | Remaining work |
| --- | --- |
| `libpong-ui18.dylib` | D84 status-provider selection, PosterBoard volume/cache handling, icon scaling, motion/setup policy, Settings identity and native cellular presentation |
| `libpong-keyboard18.dylib` | Native keyboard factory/keyplane and glyph resource contract |
| `libpong-usb18.dylib` | Gestalt identity/capability/storage/modem answers and native client lifecycle guards; actual USB transport itself is already kernel/native |
| `libpong-cellular-health18.dylib` | Native applicability of Apple-only cellular component assessment |
| `libpong-baseband-boot18.dylib` | Native boot/filesystem/QMI client policy |
| `libpong-island18.dylib` | Custom persistent aperture backing inside SpringBoard |
| `libpong-ims18.dylib` | CT/CSD/CommCenter callback, capability, signal and call-model translation |

The cellular-service exception permits a standalone service using genuine
native/driver interfaces. It does not make these existing client injections
acceptable as the final design. They are not relabelled as migrated.

The kernel's `kern.exec_inject` facility and selected patch still exist
because these seven rules remain. They must be removed when their real
replacements are complete. Separate from that mechanism,403–405 also contain
two explicit validated-file-page native text corrections following Sheng:
the AW initializer ordering and single-user MCM policy. These change native
text through the kernel; they are not described as unmodified native code.

## Host evidence and limits

- Full native22G100 arm64e kernel compiled after the final backlight and
  WLAN source changes; ordinary panic handling and Data identity retained.
- The Metal frontend linked with the matching arm64e runtime, PAC rewriting
  completed, and its discovery bundle compiled with native arm64e Turnip.
- Static bootstrap, cleaned UI library, remaining scoped adapters and the
  standalone native preference consumer compiled.
- The selected source manifest has no missing paths. Python source syntax
  and source/build/bootstrap/package references were inspected without
  generated bytecode, device tests, benchmarks or image checks.

Local source inventory and build receipts are under services406. Counts of
patch sites are syntactic source evidence, not proof of runtime execution.
No403–406 candidate was installed or booted. Speaker/volume, microphone,
receiver, full native cellular-client integration and Iris2 hardware decode
are still unqualified. The video work remains a compiled HFI/platform
foundation; no decoder readiness or decoded frame is manufactured.

Keep the phone in REC. Finish the remaining native-interface replacements,
repeat this audit over their final source selection, and keep the deployment
hold until the user explicitly changes it.
