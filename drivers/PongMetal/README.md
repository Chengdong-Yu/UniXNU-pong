# Pong Metal

Pong's A730 frontend is a device fork of upstream
[AdrenoMetal](https://github.com/UniXNU/AdrenoMetal), previously named
NativeMetal. Its native user-client implementation derives from
[Adreno740](https://github.com/UniXNU/Adreno740); Pong retains SM8475/A730
firmware, power, SMMU and scanout integration. Runtime classes, symbols and
the fixed-size wire ABI remain compatible with the selected native backend.

## Native22G100 arm64e integration (services329)

The active target is iPhone17,2 / iOS18.6.2 / Darwin24, with the measured
600-byte Metal device layout and arm64e PAC callback boundary. The current
runtime input is metal2vulkan `43d23081`, adapted with the versioned production
patch under `patches/metal2vulkan/parity329`. The input is exported separately;
existing dirty translator worktrees are preserved.

The frontend includes AdrenoMetal `51b7003` tile pipeline/pass/dispatch and
binding entry points over the real runtime. Pong does not advertise an
unqualified Apple4 family. Render lowering workers, explicit commit/submit,
persistent pipeline records and current runtime texture-recycler lifetime
fixes remain enabled. Mesa shares compiled shaders between pipeline caches
and sweeps retired BOs on cache misses; cache hits avoid the retirement scan.

Pong retains process connection leases, the process VA owner, actual fences,
no-copy page ownership, Vulkan capability checks, DMA quarantine and bounded
first-device-loss reporting. ABI1's 128-IB limit and A730 command framing stay
authoritative. Concurrent binning and hardware reset/replay require board
qualification; A740 electrical or ring values are not copied.

Native compilation passed. Device call/display/app results are recorded
separately in `migration/ios18e/services329-upstream-ims-server-app-classification.md`.

## Historical 22H374 integration

The iPadOS18 branch builds the plugin and object bridge with
`--guest-build 22H374`. `_MTLDevice` is 600 bytes on this restore, compared
with 528 on 20G81. The plugin builder requires the bridge's recorded guest
and instance extent to match, before linking. The kernel publishes
`PongMetal22H374Enabled` only according to the boot policy, and real CP/fence
readiness remains a separate prerequisite for opening the device.

`PongAdrenoMetal.bundle` resides in the prepared OS's real
`/System/Library/Extensions` directory. The iPadOS18 init does not install a
Data-backed union over that directory. The stock 22H374 renderer selects a
real available Metal device, retaining its CPU fallback when no device is
available. The display format adapter selects linear BGRA output.

`patches/metal2vulkan/0010-pong-ipados18-22H374-policy.patch` adds the
separate IOS18_7_10 runtime policy. It reads 22H374's actual format metadata
and preserves Vulkan capability limits rather than claiming an Apple GPU.

The latest captured GPU-enabled boot (services36) completed real CP init,
ZAP authentication and timestamp fences, then created Vulkan/Metal devices.
backboardd exited on the missing Darwin24 setResponsibleTaskIDs:count: SPI
before completing command buffers. services37 retains that task metadata
with the actual 22H374 signature, restores capacity after clients close and
admits the supplied restore's wallpaper processes. Accelerated presentation
remains unconfirmed. Whole-image shader priming is not currently enabled.

Build with the matching translator source and Pong Turnip library:

```sh
python3 scripts/build-pong-metal-bridge.py --guest-build 22H374 \
  --translator /path/to/metal2vulkan-22H374 \
  --output-dir /path/to/metal18-bridge
python3 scripts/build-pong-metal-plugin.py --guest-build 22H374 \
  --bridge-directory /path/to/metal18-bridge \
  --turnip-library /path/to/pong/libvulkan_freedreno.dylib \
  --output-dir /path/to/metal18-plugin
```

These commands compile artifacts without modifying a phone. Source pins,
reviewed deltas and upstream migration notes are recorded in
[the 2026-10-24 sync](../../migration/ipados18/upstream-20261024.md).

## 20G81 development reference

This is a local fork of Sheng's NativeMetal frontend and object bridge over
metal2vulkan and Turnip. The compiled path now includes stock20G81 Metal
discovery, a genuine IOAcceleratorES parent, native BO clients and GPU scanout.
**Actual Pong GPU execution and accelerated presentation remain unconfirmed.**
The most recent phone log stops before CP initialization completes.

## Actual adaptations

- `PongMetalPlugin.mm`:20G81 discovery principal class and real NativeAdreno
  ABI preflight, matching Pong0x07030002/2MiB GMEM. It follows Sheng's
  MetalPluginName/NSBundle/accelerator-port route without its diagnostics,
  private iOS17 offsets or fake capabilities. The platform must publish
  actual completed CP and qualified20G81 runtime policy before this entry
  can create a device. The plugin cannot set those readiness properties.
  `build-pong-metal-plugin.py` links a self-contained development bundle
  beside the Rust bridge and Turnip. The PID1 helper presents the bundle
  through a read-only union at `/System/Library/Extensions`, as Sheng does.
  The original Metal discovery loads its principal class; manual MTLAddDevice
  injection has been removed.
- Read the supplied20G81 cache's Objective-C metadata: `_MTLDevice` has
 528bytes and523 own methods, rather than Sheng21H461's536byte extent.
 `PongMetalAbi.h` requires the actual size and selector return/argument ABI
 before creating a Vulkan runtime or allocating the dynamic subclass.
 No private superclass ivars are written.
- Removed Sheng's iOS17 QuartzCore private context/global-offset diagnostic
 reads. Removed its CPU/memory/SHA benchmark and embedded AIR fixtures.
 Ordinary API calls still report real failures; no diagnostic workload runs.
- `supportsFamily:` uses the runtime's real answer. The original reference
 family report is retained as information, without forced Apple GPU claims.
- Restored bounded universal metallib AIR64 extraction for actual libraries.
 GPU binary members are never substituted for AIR.
- Build the Objective-C++ frontend and Rust product bridge for
 `arm64-apple-ios16.6.1`, then link `PongMetalBridge.dylib` against actual
 frameworks, with no undefined-symbol escape in this bridge link.
- Turnip builds the exact0x07030002/FD725 compiler profile and Darwin client
 backend using the shared fixed-size NativeAdreno wire ABI and4KiB BO
 alignment. It does not change the chip to A740/generic FD730.
 The optional raw builtin variant pack is absent; normal runtime IR3
 compilation remains available. No image hashing or shader pack relabelling.

## v96 actual20G81 runtime policy

The local runtime patch adds `MetalLevel::IOS16_6_1`; the Pong bridge selects
it explicitly. Pixel metadata uses20G81's actual exported
`MTLPixelFormatGetInfo` seven-word ABI, with its null feature-set query.
No macOS26/27 flags/cast classes are relabelled as iOS. Vulkan capabilities
still decide which textures the real device can use. Unknown private
reference counts/flags do not borrow Apple M3/M4 values; the device's own
implemented limits/capabilities remain the runtime's real answers.
Unqualified Apple compressed-heap layouts and lossless compressed blits
stay unsupported. The reproducible source patch is
`patches/metal2vulkan/0008-pong-ios16-20G81-policy.patch`.

## Hardware integration and remaining confirmation

Pong CP/GPU-VM/ZAP/native-client startup is now connected, with actual
timestamp completion required before publication. Phone execution is still
unconfirmed. `PongAdrenoAccelerator` uses the supplied20G81 base metaclass,
constructor and destructor. It initializes only that empty original base;
loading every IOGPUFamily dependency would duplicate the native IOSurface
provider. The native GPU service and accelerator share one BO/VM/submission
backend. The compositor owns its large address window and scanout connection.
`PongAdrenoMetal.publish` and `.clients` enable discovery for backboardd,
SpringBoard, CollectionsPoster and WidgetRenderer_Default. The seed file is the publication
policy; there is no second compiled list rejecting wallpaper clients. BOs and surfaces are imported
through the native ABI, and only completed GPU work retires displayed frames.
Successful compilation or a staged bundle does not establish acceleration.

## Rebuild, without image verification or device operations

From the main project root:

```sh
/opt/local/bin/python3.12 scripts/build-pong-metal-bridge.py \
  --translator /Volumes/PongDev/upstream/gpu-pong/metal2vulkan \
  --output-dir /Volumes/PongDev/build/Pong-iOS16-adreno-development/metal

/opt/local/bin/python3.12 scripts/build-pong-turnip.py \
  --mesa /Volumes/PongDev/upstream/gpu-pong/mesa \
  --abi-directory /Volumes/PongDev/upstream/gpu-pong/NativeAdreno \
  --tools-directory /Volumes/PongDev/build/Pong-iOS16-adreno-development/tools \
  --venv /Volumes/PongDev/build/Pong-iOS16-adreno-development/venv \
  --output-dir /Volumes/PongDev/build/Pong-iOS16-adreno-development/turnip
```

The translator uses NativeMetal's seven bridge patches at its pinned
720ef1ce revision. Mesa uses UniXNU's nine Darwin/compiler/import patches
at85fda3b3. Source pin identifiers identify upstream code; no image hashes
or readback checks are performed. Dependency licenses remain in their
source trees: NativeMetal MIT, metal2vulkan GPL/LGPL, and Mesa per-file
licenses. Product archives, frontend objects and exact build commands stay
beside the local libraries; no phone installation or runtime test is run by
these scripts.

## Native surface layout (services339)

Every explicit IOSurface plane now uses the planar bridge, including a single
BGRA plane. Chroma metadata is supplied only when a second plane exists. This
preserves the runtime's real row/overlap and allocation bounds rather than
misclassifying a logical landscape view as a plain portrait buffer. Texture
rotation, framebufferOnly and isDrawable getters report the runtime descriptor.
Native compilation passed; device outcomes remain separate.

## Native22G100 icon service integration

The native frontend includes upstream CoreImage kernel discovery, external-function names, native compiler stitching, linked functions, automatic-heap texture fallback and direct device-memory answers. Current integration also fills the base device limits from actual runtime answers, stores compiler replies beside a writable pipeline cache, uses Metal's native cache subdirectory and tolerates unavailable disk caches through the runtime's existing optional-cache policy. The private account fallback preserves ownership boundaries. The device profile and Metal queue/draw/dispatch completions remain real; no Apple GPU profile or transparent icon is substituted.

`native_icon_services18.py` in the device repository configures the original22G100 iconservicesagent job with Sheng's current artwork policy. The accelerator's explicit GPU grant includes that process. These changes require matching kernel/runtime deployment and actual artwork qualification; successful compilation does not establish complete Settings or wallpaper rendering.

## Native half-float presentation, source candidate406

Scanout wire3 retains the fixed record sizes and identifies BGRA8 or actual
RGBA16F source pixels. The frontend uses the upstream GopFramebuffer half
code thresholds and existing real AIR conversion kernel to write opaque
SDR panel output. Actual command completion remains mandatory; uncertain
DMA is quarantined, and half-float input cannot enter the CPU BGRA path.
The matching arm64e frontend/discovery bundle compiles. The forced native
compositor format and poster SDR-argument injection are retired in the
device source, but deployment and boot are held by the user. Direct packed
XR or multilayer half-float scanout is not implemented by this change.

## Native scaled workspace, source candidate412

The own standard presenter accepts protocol4 source dimensions separately
from the physical output mode. A new GPU kernel samples pixel centers with
clamped bilinear filtering, using the existing half-to-SDR code tables for
RGBA16F and opaque BGRA for8-bit sources. Sampling/filtering is in SDR code
space. Horizontal and vertical transforms fill the actual panel; the native
UI workspace and physical pixel geometry remain explicitly separate.

The kernel/host validate dimensions and pitched extents. Only a completed
GPU command permits scanout success; failure and uncertain DMA lifetime keep
the existing quarantine. The new AIR is assembled/inlined and embedded in
the plugin by `scripts/pong_scanout_shader.py`, so the unchanged Rust bridge
does not need recompilation. The plugin compiles and links against the
matching existing22G100 bridge; no physical scaled-output result is claimed.

The selected D84 software workspace is1290×2796 at scale3 (430×932 points),
while the real Pong panel and HID transport remain1080×2412. This supplies
the original OS's native screen-specification path; no native status factory
or layout method is required to introduce a new provider class. Packed XR
and multilayer half-float composition remain outside this scaler's scope.
