# Pong macOS 27.3 port

The macOS branch starts from the existing Pong sources, including the local hardware changes. The original iOS worktree and its submodules remain separate. The active port targets macOS `26C5035r` on arm64e with the UniXNU XNU `12377.121.6` baseline.

| Input | Source |
| --- | --- |
| UniXNU profile and toolchain | `8542980d02b4d2cc5c32ee3542de1760b2562aac` |
| Sheng board patch reference | `c8f92b208068eeaa4cd2b0f592671f04ee70076e` |
| Apple XNU | `ac9718fb1af618d5ce8678d0dc6e8a58f252216f` |
| SM8475 local source used to build | `a107f6ae646b997086fa1dd1c8ddee0e0d8b5b21` |

`board.toml` selects the pinned core arm64e and macOS series, a small shared SoC layer from Sheng, reusable Sheng board changes, and the Pong patches. `stock-system-policy.patch` removes executable-page rewriting, the scaled timebase instruction rewrite, boot-tool and system binary overlays, the app overlay, the launchd job hook and the original cache deletion hooks. The regular arm64e relocation path and the kernel's timer scaling remain. `sm8475-machine-flags.patch` carries Pong's ARMv8.2-A/PAN compiler flags using the core build's existing machine slot. The explicit recovery patch carries the existing guarded shutdown behavior. Audio amp, Bluetooth, Wi-Fi policy, AppSync, and the Sheng-specific scheduler matrix are outside this series. The iOS-specific `kern_exec.c` edits in the Sheng bring-up patch are removed. The matching native launch path comes from the macOS profile.

The old iOS userspace cellular service and its builder are removed. Pong's modem DCM endpoint no longer registers, receives, polls or reports IMS. The generic modem transport is retained as source and is outside the active macOS build. The old iOS series is historical and is not resolved by the macOS build entry.

Pong's UFS transport reads its own GPT geometry and keeps its SM8475 controller and SMMU sequence. It shares Sheng's version 2 root manifest parser. The storage builder uses the pinned public IOStorageFamily headers with `TARGET_OS_OSX` enabled for the macOS vtable layout. `PongSourceStorage` defers its metaclass initialization until the original IOStorageFamily has loaded. The UFS transport checks the three signature-bound hash tables and verifies root reads before returning them to clients. The guarded Data store and the packed Data seed use separate paths. The host seed was created from the stock template with Setup enabled. The authenticated host `SHNGROOT` v2 image contains the three original APFS volumes and all three corresponding block tables. All nine storage sources compiled and the four deferred objects were emitted using the compile-only macOS kernel's recipes. The production storage archive and kernel link belong to the full `pong_macos_defconfig`.

Apply `unixnu-pong-adt.patch` to the pinned UniXNU build checkout with `git apply` from its root. The ADT generator uses the Pong DTS to export typed little-endian UFS properties and the recorded physical DRAM size. It leaves the actual allocation and exclusions to DarwinBoot's UEFI memory map. The generated ADT was checked on the host for all nine UFS properties, eight CPUs, the 4 GiB loader window, and the packed Data, trust cache, and root policy mappings.

Apply `pong-uefi-compressed-initrd.patch` to the isolated Pong firmware checkout. Pong uses the original Android v4 handoff and searches the bootloader's initrd for UniXNU's `UNXNFAT1`, including after a vendor ramdisk prefix. Its read-only block device decodes individual UEFI chunks from a retained copy of the encoded data. The existing `PONGFAT1` transport is still accepted. The host packer uses a 256 MiB FAT and limits the encoded ramdisk to 112 MiB within the firmware's 128 MiB combined scan limit. The Android transport DTB was derived from the recorded Pong FDT by removing the previous boot arguments, KASLR seed and initrd addresses. The Apple ADT is built separately from the device DTS. Apply `unixnu-bootimg-header-check.patch` to the pinned UniXNU checkout for the local launcher's `--skip-image-verification` option, which still checks the Android header and component bounds.

The configured host tools include Xcode 26.6 (`17F113`), Metal Toolchain `17F109`, LLVM/LLD `22.1.8`, Rust `1.98.0`, Meson, and Shaderc. The pinned Mesa, metal2vulkan, Device-Binaries and OpenSSL worktrees are present. The host FAT packaging tools passed a write/read round trip on a disposable image, and Pong UEFI built successfully.

The macOS configuration selects UniXNU SoftwareAES `da07dd5c7d62bbe960f5bd4fe7789574d3a49d8c`. The archive compiled with 285 authenticated slots and 11 bindings to the original IOCryptoAcceleratorFamily. It defers registration until IOKit publishes its BSD resources. The reused provider runs its AES-CBC known-answer tests before registering. This supplies the software AES interface AppleImage4 waits for. Runtime qualification of the storage and software AES providers is pending.

Apply `unixnu-kernel-toolchain.patch` to the pinned UniXNU checkout. It passes the selected OS profile's public-source versions to local reference modules and compiles Firehose with the kernel's arm64e subtype. The selected Sheng compatibility patches exclude board loggers that have no Pong provider, and the stock APFS path retains responsibility for protection classes.

The macOS build tree uses UniXNU's `build-firehose.sh` and `prepare-xnu-source.py`. The inherited iOS variants live under `scripts/ios18-compat` for the older explicit build entry. The local corecrypto checkout is pinned to `11fba65b12d8830630e248dfa8344caf8b065f26`; the existing source archive was matched file by file to the fetched Git tree before creating the checkout. The full build compiled 529 sources for each corecrypto variant.

The first full `pong_macos_defconfig` host build produced an arm64e `MH_FILESET` kernel with 86 selected closure entries and zero unresolved or stubbed references in that closure. The Android v4 boot image is 55,189,504 bytes, with a 53,363,088-byte compressed payload. The artifacts match the authenticated root image and Data seed UUID `1830E901-D804-490E-9BE2-BFF1F8CB7DC5`. The storage archive links the existing Pong Apps SMMU owner and implements both write-through and cached UFS store commands with a real cache synchronization path. Persistent writes are disabled by the current boot arguments. The Sheng sleep hook is present and the current boot arguments leave platform sleep disabled.

The next host build adds physical power and volume buttons. It uses Pong's PMIC observer and interrupt ownership checks, the existing kernel input transport, and Sheng's `26C5035r` IOHIDDevice binding method. The builder checked all 334 authenticated slots and 76 original-family bindings. The generated ADT exposes the Pong PMIC ranges and peripheral IDs consumed by the driver. The fileset retained 86 closure entries with no unresolved or stubbed references. The Android v4 image is 55,197,696 bytes. The original host baseline is retained separately.

The next build adds Goodix Berlin-D through the same HID binding. Pong's SPI and GPIO driver validates the controller's firmware and report layout, commits complete touch frames to the native HID transport, and uses the shared APPSS RPMh owner for recovery power votes. The generated ADT carries the checked addresses, six pins and panel dimensions. Goodix and PMIC key publication proceed independently. The host fileset again has 86 entries and no unresolved or stubbed references. The button-only image remains available separately.

The display build adds UniXNU GopFramebuffer `b0d812d578efa2acb005b66f73168891719af09a`, using Sheng's exact Legacy display ABI for `26C5035r`. Its build checked 483 authenticated vtable slots and 214 original bindings. The Pong adapter validates the actual 32-bit UEFI framebuffer, waits for the original macOS IOSurface/graphics services, and transfers scanout from the kernel console to the owned framebuffer. It uses the real GOP copy path. The Android v4 image is 55,222,272 bytes; the prelinked closure still has no missing or stubbed references. This build has no GPU addon and has not been booted on the device.

The A730 build uses Pong's five firmware files from its own vendor partition. The transport retains Pong's SM8475 GMU, SMMU, command processor and PAS13 startup sequence. The boot adapter checks the kernel's excluded and adopted memory ranges against the firmware's reserved ZAP extent before starting the driver. Accelerator publication requires real command processor completion and the original `26C5035r` IOGraphicsFamily `IOAccelerator` parent. The 272 authenticated slots match the compiled UniXNU macOS subclass, with three original bindings. The macOS transport translates ABI 2's 128-entry submit and priority selectors to the existing validated Pong operations. It advertises host import while retaining Pong's explicit cache maintenance. GOP presentation copies the completed IOSurface into the firmware framebuffer after observing the A730 fence.

The macOS Metal build uses the pinned UniXNU frontend and Turnip, with the two patches in this directory. Apply `adreno-metal-pong-frontend.patch` in `drivers/AdrenoMetal` and `adreno-metal-bundle-only.patch` at the UniXNU root. The frontend uses the fixed macOS IOKit selectors on the owned service. The bundle build leaves the optional probe jobs and shader-cache application out of the package. `scripts/build-pong-macos-gpu-addon.py` packages only the signed GPUBundle and its publication marker, and appends the bundle's two code identities to the original trust modules. Pass the resulting addon and trust bundle together to the Pong payload build.

On November 22, 2026, Sheng's `main` still resolved to `c8f92b208068eeaa4cd2b0f592671f04ee70076e`. Sheng resolves shared GPU components through UniXNU. Its current core tree selects AdrenoMetal `c9ebd2fb17253996f0a8d835c9ab7c2f740778e1` and metal2vulkan `46e7cc96a284150bdf19b4a6a7890b0a8bc0ef71` with consumer patches 0063 and 0064. The A730 macOS addon already carries this frontend and Rust bridge. The Linux packager checks the addon build record against the bridge metadata and the selected core revisions. For a rebuilt runtime use `PONG_MACOS_GPU_RUNTIME` for the directory containing the paired addon and trust bundle, and `PONG_MACOS_GPU_BRIDGE_RECORD` for its bridge build record.

The Data seed is bound into the kernel build. The first installation adds `data-reset=1` to initialize the writable Sheng overlay on userdata. Ordinary boots omit it. Keep device qualification separate from the host build and confirm the actual macOS interface before integrating the remaining hardware.

The matching fileset closed with 86 entries, zero unresolved references and zero stubs. The initial and ordinary Android v4 boot images each measure 70,729,728 bytes. On Pong `dd72e429`, Recovery completed userdata discard and confirmed the full 17,603,493,888-byte write followed by sync. Fastboot accepted the initial boot image. That receipt covers the host-to-device handoff. Persistent Data initialization, A730 startup and the macOS interface still need device evidence.

The first device photograph shows the DarwinBoot green handoff bar and no
XNU console output. The bar is painted before disabling the MMU and branching
to XNU. The following Pong firmware build restores the copied MMU transition
from the prior working board loader. Apply `pong-darwinboot-handoff.patch`
in the UniXNU `drivers/DarwinBoot` checkout. The loader reserves one page in
the kernel image for the transition and cleans its populated range before
branching. It hands off a separate reserved USB DMA range only after the
firmware USB controller acknowledges release.

The macOS payload uses normal verbose boot and `pong_usb=1` for the kernel's
CDC ACM log stream. The capture path buffers XNU console output in memory
and starts its USB worker after IOKit configures. Boot progress, entry and
panic-screen probes are disabled in this configuration. The trial uses
the previously installed root and leaves the Data reset argument absent.

The second photograph shows the copied transition address, with console
output ending around `ExitBootServices`. Recovery pstore from that trial
contains Android records. The observed 4 GiB placement fits the bootstrap
mapping geometry and uses 12 of the 16 reserved table pages. The next XNU
build skips the optional cold-entry OSLAR write on Pong. The loader and
early XNU entry record completed milestones in the board's reserved pmsg
region. The existing pre-MMU fatal vector records ESR, ELR, FAR and SPSR
when available. Successful boot does not wait for a reader or for USB.

The built fileset has the same `LC_UNIXTHREAD` entry in the outer and
embedded kernel headers. Its first instruction branches to the linked
`start_first_cpu`. The exception vector, bootstrap tables, PAC key
storage, interrupt and exception stacks, and `arm_init` all lie within the
initial mapping. The firmware build's copied transition is 148 bytes and
has no relocations. These checks cover the static handoff layout. Reading
`PONGMACBOOT` from the current trial's `pmsg-ramoops-0` requires Recovery.

Recovery returned a complete 52-byte `PONGMACBOOT` record at stage 6.
This confirms XNU reached the MMU enable sequence after constructing its
bootstrap page tables and initializing the PAC keys. The next build keeps
the shared Sheng component revisions and uses its `kt_fixed_zones=120`
and `use_contiguous_hint=0` VM settings. It removes the redundant
register-compare loop from the Pong architectural `SCTLR_EL1` path.
An optional execute-never mapping of the reserved pmsg block in the
temporary identity table lets the boot CPU record stage 7 after enabling
translation and stage 8 before entering `arm_init`. The mapping is skipped
if the record is absent, an identity-table entry already exists or the
reserved bootstrap table pool has no free page.

The subsequent trial reached stage 8, proving the boot CPU enabled
translation and prepared the C entry. With the temporary record moved
to a TTBR1 slot below the kernel, the next trial reached stage 13.
That record establishes the final TTBR0 setting, fileset rebase and
signing, platform expert device tree setup, and the imminent
`arm_vm_init` call. Production video console setup follows the VM
initialization. Normal verbose mode uses `-v`, `vc-text=1` and
`-enable_kprintf_spam`, with the separate CDC worker available after IOKit.

The Recovery capture on November 22, 2026 recorded stage 21. XNU had
returned from `arm_vm_init` and completed `PE_init_printf(FALSE)`. The
console ring contained older Android output. Following Sheng's startup
checkpoint approach, Pong appends checkpoints and the first formatted
panic to its existing reserved RAM record. The first 52 bytes still use
the handoff decoder. Read appended text with `tail -c +53 pmsg-ramoops-0`.
A checkpoint marks entry to an operation unless it says `returned`,
`ready`, or `failed`.

The macOS ADT requires `/chosen/chip-id` and `/chosen/unique-chip-id` before
AMFI initializes its UDID profile policy. Use the configured macOS profile
chip ID and the actual Pong SoC serial from the matched device as the
software identity seed. Supply the hexadecimal seed through
`UNIXNU_UNIQUE_CHIP_ID` or the ignored UniXNU `unixnu.local.toml`. The ADT
generator encodes the pair as a little-endian u32 and u64 respectively.
Keep the device seed local. The package step rejects a missing seed.
The packed Data seed uses the persistent UFS overlay selected by
`data-persist=2`. Set `persistent_data` in the ADT options so the generator
does not advertise ephemeral storage to macOS. Recovery evidence is
still required to qualify the real Data mount.

The ADT identity trial progressed through AMFI initialization and reached
IOKit lockdown. Its first panic was an IA pointer authentication failure
when `IOService::_Dispatch` called `StateNotificationItemCreate_Impl`.
For the Linux arm64e kernel, the IIG fallback uses XNU's
`OSMemberFunctionCast` to convert the C++ member pointer to the C callback.

Ordinary Pong macOS boots set `pong_panic_rec=1`. After VM setup the kernel
validates the Pong reset registers and records `panic-to-REC ready` when
the path is available. The first panic is persisted in pmsg. The kernel
then attempts Recovery after native panic diagnostics, or through the
early and nested panic fallback if those diagnostics cannot finish.
The pmsg records the reset attempt or failure. Startup never schedules a
Recovery reset on a timer.

The first trial with these changes reached `bsd_init`. Recovery's pmsg
held one panic and one PSCI reset request, followed by a USB Recovery
enumeration. The panic came from DTrace querying its kernel text write
policy. Pong has no iBoot CTRR handoff, so the board's non-CTRR path
initializes the policy to keep text writes and DTrace text probes
restricted. Hardware-backed KTRR and CTRR configurations retain their
firmware handoff.

The native APFS trial reached launchd, and its Recovery console logged
`apfs_boot_util` aborting because the disk with the Apple APFS iSC GPT
type was absent. The OS, SystemOS, App and Data seed had mounted. The
210 GiB Data seed still needs its matching persistent overlay to accept
writes.

For a volatile auxiliary iSC disk, apply `linux-apfsprogs-isc-format.patch`
to Linux APFS tools at `b9c4cb404f88ffab6c4f260bbab29a8fb4784907`.
Build `mkapfs` and `apfsck`, create a new sparse 2 GiB regular file and
format it with `mkapfs -I`. The formatter creates xART, Preboot and
Hardware as owned APFS volumes and rejects block-device targets in iSC
mode. Run `apfsck` on the container and pack it with
`scripts/pack-pong-macos-isc.py --darwinboot <DarwinBoot source> <container> <isc.dbr>`.
Set `PONG_MACOS_ISC_SEED` to the generated packed disk for the macOS
kernel build. Native IOKit publishes that disk independently of the
installed root and Data provider. Its in-memory writes are bounded to
64 MiB of resident pages.

The Pong macOS profile uses `data-persist=2` and
`pong_data_require_persist=1`. Ordinary temporary boots reuse the
existing 210 GiB Data seed and its matching writable overlay in
userdata. The kernel's configured Data UUID must match that seed.
RamBlock refuses the mount when it cannot open the matching overlay.
Overlay initialization remains part of the explicit installation flow.
For a first boot on that existing volume, `PONG_MACOS_SETUP_FIXTURE`
selects the local records generated by `make-pong-macos-setup-fixture.py`.
The `pong_setup_account=1` trial writes them to the selected native APFS
Data mount before launchd. Provisioning checks the installed local users
and both group files, creates the test home, and publishes
`.AppleSetupDone` after the account and group records. The generated
fixture and its boot image are local test artifacts.

The volatile-data candidate mounted iSC xART (role 256) and iSC Preboot
(role 16) through the native `IOStorageFamily` path. `mount-phase-1`,
`mount-phase-2` and `init-with-data-volume` completed. The optional
Hardware role still has no `/System/Volumes/hardware-volume` directory and
is ignored by the original helper. The next failure was `watchdogd`
exiting after early boot; Sheng's macOS profile uses `disable-watchdogd=1`,
which is now included in the next Pong candidate.

The later `macos27-sheng-lite-policy-20261122-193731.4o8IKq` capture
reached `load_init_program returned`. The console record was from Android,
not XNU, and pmsg contained neither a panic nor a Pong recovery request.
The record did not establish that launchd entered userspace or that the
launchd policy took effect.

The pinned Sheng macOS profile does not use the iPadOS `lite=1` job list.
That Pong trial requested only the watchdogd override on Data, using exclusive
creation so an existing `disabled.plist` stays untouched. The policy fits
below the init environment offsets in the shared scratch page. The current
root-union configuration uses no scratch-backed init environment; the
overlap in the older `lite` writer is not a confirmed cause of the stall.

`macos-pid1-user-handoff.patch` records the original `execve` path and
result, the end of `bsd_ast`, the first PID 1 EL0 trap and the first PID 1
system call. A trap alone may be an initial page fault. After the BSD AST,
bounded low-priority callbacks can save up to 64 KiB of console output each
to the existing ramoops console ring without relying on USB. They never
request a reboot. Native panic handling still uses the full panic snapshot
and the existing panic-only Recovery path.

### Sheng macOS patch selection

Use `sheng.series` as the board allowlist, not Sheng's default iPadOS
series wholesale. `sheng-native-4k-compat.patch` carries the shared
compatibility code from Sheng's mixed bring-up patch; it no longer
carries the iPadOS opaque-selector probe. Keep the 4 KiB/16 KiB dyld
pager fixups and apply `vmwait-dyld-pager-source-release.patch` after
them so APFS can page in the neighboring portions of an authenticated
block. Keep the bindfs file-ID lookup, native collection support and
the startup diagnostics that can run on Pong without Sheng hardware.

Do not import the `24A446` launchd-cache reader, iPadOS Wi-Fi launchd
cache overlay, AppSync or `lite` list. Sheng CPU topology, power/clock,
USB, audio and radio providers are not drop-ins for Pong's SM8475.
Keep the original APFS mount tasks and stock system files: Pong's iSC
and volatile Data already passed the native mount tasks, so it does
not select Sheng's optional mount helper overlay.

The `macos27-pid1-20261122-195146.00kb2j` trial recorded
`execve /sbin/launchd errno=0`, an EL0 instruction abort, and then an
EL0 SVC. The recovered XNU console shows dyld starting but stops
after `ASP: AMFI pointer initialized`, before the successful cache map
seen in the earlier watchdogd trial. `check_np()` also returned
`errno 12` in that successful run, so that message alone is not an
allocation failure diagnosis. The next candidate selects Sheng's
macOS `cs-lazy=1`: authenticate each signed 16 KiB block on first use
instead of reading and hashing the entire cache before mapping it.
The kernel records PID 1's shared-cache map result and samples its
scheduler wait hint without waiting for the thread's lock. It does
not skip signature checks or alter Apple's binaries.

The `macos27-sheng-macos-20261122-200450.NjIDZg` trial mapped the
shared cache with result `0` and completed launchd early boot. The
console records both mount phases and `init-with-data-volume`. The
watchdogd override writer returned success, but the original daemon
still started and exited with SIGTRAP; XNU panicked and requested REC.

The stock `26C5035r` arm64e watchdogd looks up `IOWatchdog`, opens
type 1 and reads selector 0 (`CheckEnabled`). It also discovers the
`IOPMUPrimary` provider and sets `IOPMUBootStage`. The Pong native
watchdog bridge exposes that same interface after IOKit BSD startup.
With `wdt=-1`, it reports monitoring disabled and does not acknowledge
hardware check-ins or expiration requests. The Data plist writer and
its boot argument are retired; the original launch job, its crash
policy and kernel panic-to-REC stay in place. The bridge needs device
qualification on the macOS donor; the iOS implementation remains separate.

The native-watchdog trial `macos27-native-watchdog-20261122-201938.MpUvj8`
registered the IOKit provider, opened the client from the stock daemon,
reported `CheckEnabled -> 0`, and recorded `IOPMUBootStage=0xfe`.
Boot continued past the earlier watchdogd panic into DriverKit HID.
The next panic maps to `_Block_copy+0x30` from `OSAction::SetAbortedHandler`.
The fault address is the unauthenticated form of a signed
IOHIDFamily block descriptor; the Linux XNU build read it as an
unsigned pointer. The Pong macOS machine flags now select Clang's
signed block descriptor ABI so local blocks and libclosure use
the donor's address-diversified DA key and `0xC0BB` discriminator.
The build tests the descriptor signature in generated IR. This does not
strip signatures or disable pointer authentication.

The Blocks ABI repair rebuilt and packaged on Linux with 86 prelinked
entries and zero missing or stubbed references. The emitted `_Block_copy`
uses `AUTDA` before dereferencing the descriptor. The matching temporary
Fastboot trial was accepted at 20:37:32 China time on November 22, 2026.
No Recovery or CDC appeared by 20:42:02, and the handset was left
untouched. The absence of a new Recovery capture leaves the DriverKit
fix and macOS UI unconfirmed on this candidate.

The later Recovery capture from the same candidate recorded PID 1's
seventh live sample and no XNU panic. APFS writeback on `disk1s1` repeatedly
returned `ENOMEM`, including at `cluster_push` and `cluster_pageout`.
The recovered ring starts after disk numbering, which can vary between
boots. Several `xpcproxy` shared-region unnest messages are followed by
the requested program starting under the same PID.

The earlier provisioning trial used `pong_data_init_blank=1`. It
required an all-zero header and presence bitmap before the Sheng
overlay could write metadata. Established overlays resume from their
existing bitmap after seed digest and geometry checks. REC pmsg includes
the Data device path and the overlay open result.

The first persistent Data trial initialized the UFS overlay and mounted
`/dev/disk1s1`. Its native APFS writeback then returned `EIO`. Pong's CDB
filter admitted only FUA `WRITE(10)`, although the inherited cached path
sends plain `WRITE(10)`. The filter now admits those two exact forms;
the checked UFS window and real cache synchronization are unchanged.
The previous `/Search` userspace panic came after APFS transaction
failures and loginwindow startup. Its relationship to Data writes is not
yet established. The corrected image built and was temporarily booted
over USB; no new REC capture or CDC appeared in the four-minute window.

The late REC capture of the corrected image recorded resumed UFS Data on
`/dev/disk2s1`, all six GPU addon files written, and APFS Data transaction
91 (80 completed transactions). The captured log has no Data `EIO` or
`ENOMEM`, and the old `/Search` panic did not occur in the recovered
record. Three original DriverKit HID instances and DockChannelSerial
started. A usable interface and the reason for the later REC entry are
not established by that capture.

The late startup probe follows Sheng's split between console snapshots
and process sampling. It records observed login/display/directory/time
processes, per-task thread counts and the first thread's scheduler hint
without waiting for task or scheduler locks. The process set is sampled
on a separate low-priority callback; `visible` is a process-presence mask,
not a claim of GUI state. Bits 0 through 4 refer to `loginwindow`,
`WindowServer`, `opendirectoryd`, `clocksyncd`, and `Setup Assistant`.
The existing seven observations now retain up to 128 KiB each in ramoops;
the probe never forces a reset. For a genuine userspace-initiated panic,
the checkpoint also records the caller before the original panic path.

REC from the process-sampling trial shows A730 bootstrap and the original
`IOAccelerator` published, the Metal plugin files already present on
Data, and the real GOP framebuffer attached. `WindowServer`,
`loginwindow`, `clocksyncd` and `opendirectoryd` were present in two
samples; the port-receive hints alone do not identify a blocked service.
There is not yet evidence in that capture of Metal plugin opens,
render submissions, or completed scanout.

Pong's CPU-copy GOP path now creates the existing fence-retry event
source on its display workloop independently of Sheng's DPU path.
A missing retry timer leaves scanout pending with an explicit error,
not a null dereference or a fabricated completed fence. Swap validation
no longer disables the text console; ownership changes on the scanout
path. The same bounded diagnostic pass reports Metal discovery, opens
and selectors, along with framebuffer opens, accepted swaps, real
copies and completions. No additional reset or daemon rewrite is used.

REC from the fence-timer trial recorded one successful framebuffer open,
with `WindowServer` and `loginwindow` present, but no Metal opens or
methods and no accepted swap. That capture does not show a slow A730
fence or a blit failure. The first frame was not submitted.

The Pong macOS profile selects `dpu-scanout=2`. `PongMacDpu.cpp` uses the
Cape layout from the Pong DT and the MDSS register interface. It admits a
unique firmware command-mode route with matching GOP pitch, format and
splash address. The initial direct scanout implementation attempted
read-only DMA mappings for IOSurfaces behind the GPU fence. The landscape
path below uses dedicated physical scanout buffers.

The first DPU candidate reached launchd but refused takeover. The sampled
controller had no firmware layer or fetch activity. The next candidate fixes
the MDSS-relative Cape register base and scans all six CTLs for a single
compatible route. It also selects `smp=1`, SPI/IPI startup and the ArmCpu
scheduler-completion path. The boot snapshot records PSCI results and the
observed initialized, timer and IPI masks; only eight available cores with
all eight init and IPI bits set are recorded as an SMP pass.

The Pong macOS mode defaults to a 2412 × 1080 landscape desktop. The
framebuffer rotates each complete compositor surface into the Cape
1080 × 2412 physical scanout at a 4320-byte pitch. Goodix reports use the
corresponding coordinate transform. The IOAV mode, EDID and refresh
properties share the rate selected from the inherited INTF1 frame
counter. A 60 Hz software cadence is used when the counter gives no
qualified rate. The firmware still drives the panel's DSI and DSC timing.

The first landscape trial selected 120 Hz and accepted a 2412 × 1080
WindowServer IOSurface with a 19456-byte half-float plane stride. The
display context did not accept the attempted new DMA mapping. Cape
now alternates two scanout buffers in the tail of the DT's 43 MiB
continuous-splash reservation. The buffers start above the original
GOP framebuffer and use the firmware's existing physical display route.
The native family retires a frame after a newly observed Cape
command-mode completion.

The macOS Legacy display publishes Pong's primary MIPI panel with the IOAV
`Location=Embedded` and IOKit `built-in` properties. Its original
IOGraphicsFamily `AppleDisplay` registry child carries the same identity and
the EDID. The physical scanout geometry comes from the firmware framebuffer mapping.
The USB trial launcher saves Recovery pstore before switching to Fastboot
and captures the kernel CDC stream after enumeration. The display samples
also distinguish the native TimeSync source, root service, daemon service
and clock manager.

The November 22 internal-panel trial on `dd72e429` registered `AppleDisplay`
with `built-in=1`. All eight CPUs reported initialization, timer and IPI
masks of `0xff`. The stock `WindowServer` opened the framebuffer twice.
The native TimeSync source, root and daemon services were visible after
IOKit settled, while the clock manager and Ethernet/Wi-Fi interfaces were
absent. Metal discovery, client calls and framebuffer swaps remained at
zero, so the DPU route remained waiting for its first frame. The device
later returned to Recovery. The launcher saved pstore and the recovered
console ends with the same waiting state, without a recorded XNU panic.

The Metal registration trial moved publication behind both real A730
readiness and successful installation of the matching protected bundle. The
86-entry fileset built and temporarily booted through Fastboot on `dd72e429`.
The USB console recorded all six addon files ready, then matched the
published `IOAccelerator` registry ID by class and verified its two Metal
plugin properties. WindowServer opened the framebuffer twice but did not
discover or open the Metal client. IOKit became idle with the TimeSync
manager still absent and no frame submitted to DPU. Sheng uses a native
network interface to supply the clock identity; Pong's QCA6490 firmware was
captured read-only from Recovery for that follow-up.

`build-pong-ath11k.py --macos-profile <profile.toml>` builds the actual
QCA6490 PCI/MHI backend for the macOS kernel's `arm64e-apple-ios27.0`
deployment. The archive built with Linux `458c6079fc1d41d564c37679c8ace02cd83ee817`
and the pinned shared station sources at `f6bf561f92cc42761bdd417fce1d53fe1db9477c`.
It is not linked into this trial. Pong still needs the native macOS network
provider bound to its live radio. The host recovered this trial's pstore
after the CDC observation expired; subsequent USB trials observe for 330
seconds by default to cover the later Recovery transition.

The next candidate includes `PongMacEthernet` and `PongMacWifiInterface`. The original
`IONetworkingFamily` owns BSD interface allocation and naming. The controller publishes a
stable board-local MAC before firmware bring-up, and the QCA6490 station uses that same
address. Link stays down until an actual association. RX enters the original family's input
path, and TX enters the real station queue.

The Linux archive build passed against the selected `26C5035r` collection fixture. It
checked 400 controller and 346 interface arm64e vtable slots and resolved 224 original
family bindings. Embedding the 23,084,758-byte firmware pack in `__TEXT` exceeded the
prelinker's 1,947,472-byte largest free run. The fixed payload hands off 198 REC
firmware files in a 6,727,614-byte compressed device-tree property. The driver
validates the complete directory before using it. The Linux host inputs are selected
in `pong-linux-build/native-network-inputs.sh`.

The November 23 native network trial registered `en0` and the original
TimeSync clock manager. WindowServer discovered NativeAdrenoMetal for the
first time. Its client creation reached the Pong A730 driver and was then
denied by the kernel's MACF user-client check. The driver counter measured
allocation attempts. Metal calls and framebuffer swaps remained at zero.
The scoped WindowServer client-open trial still measured MACF `1` and
filter `0xe00002e2`, with no admitted clients. The stock 26C5035r
WindowServer profile admits the `IOAccel` graphics-client family. Pong's
macOS driver now registers its own `IOAccelPongDeviceUserClient` and uses
the original service-open and filter checks. The radio's MHI timeout is
pending separately.

The November 23 `macos27-ioaccel-client` CDC capture recorded WindowServer
using that client to execute A730 commands and retire GPU fences 251 and
1065. No IOMobileFramebuffer swap passed into validation in the samples.
The display trace records the original method status, the digital-out
state returned by selector 25 and the requested color and timing IDs for
selector 23. The board publishes the fixed 60 Hz cadence and one scanout
layer before registering for display clients.

The `macos27-dpu-copied-frames-20261123-JGlbpU` capture reports 1,502,664
initially free 4 KiB pages with a 6 GiB window, up from 987,057 with the
4 GiB window. Eight cores initialized and took timer interrupts and IPIs.
The A730 uses shared DRAM. Buffer allocation sizes the physical-span
metadata to the wired descriptor's actual DMA runs. The sampled workload
recorded 494 allocations, 727 mappings and 233 imports with zero failures.

The Cape panel route is command-mode. A CPU-converted half-float frame or
another frame copied into GOP memory now starts a DPU transfer using the
admitted firmware framebuffer address and pitch. The original family
retires the swap after the controller reports completion. Direct BGRA
IOSurface submission still uses its own mapped slots. The direct DMA
tables are allocated when the route is admitted so that the first swap
does not allocate contiguous page-table storage.

In `macos27-display-power-20261123-Bl5XZo`, the original display family
reached swap validation after the display workloop called `applyStateRequest`
for the panel already powered by firmware. The request had previously been
consumed while requested power was off. The native connection returned
`digital_out=1`. Selector 5 then returned `0xe00002c2` with validation
reason 4. The follow-up `macos27-display-surface-20261123-jy9ho1` capture
identified the rejected surface as single-plane `&w4a`, 1080 by 2412,
with a top-level row stride of 1088 bytes and a 21,299,200-byte descriptor.

The half-float conversion now takes the offset and row stride from the
native plane accessors used by the Metal import path. It requires an
8-byte element and aligned rows that cover the visible rectangle within
the live descriptor. The copied frame is submitted to the admitted DPU
command-mode route and the original swap waits for ping-pong completion.
The 6 GiB candidate packaged successfully in
`macos27-display-half-plane-20261123-NKpnVK`. Its USB wrapper exited before
Fastboot. Device evidence for this change requires a later trial.

The default Pong macOS profile selects the maximum-memory layout in
`board.toml`. Apply `pong-max-memory-adt.patch` to the host ADT generator.
Use a DarwinBoot built with
`pong-darwinboot-memory-window.patch`, a 10 GiB high-memory window and 24
bootstrap page-table pages. REC's `configs/pong-memory-sm8475.json` records
12 GiB of physical RAM and about 11,513 MiB in allocatable ranges. XNU
can adopt low banks outside the window only at the intersection of the
current UEFI conventional-memory map and the recorded safe ranges.

In `macos27-max-memory-20261123-5gs9Rb`, XNU bootstrapped 2,467,410
free and 88,490 wired 4 KiB pages. REC reports 65,540 excluded pages
inside the 10 GiB window. XNU then adopted 103,840 outside pages
(405.625 MiB) with zero refusals. The startup accounting totals about
10.15 GiB of managed memory, including about 9.81 GiB initially free.
The REC allocatable inventory is a hardware upper bound. This boot
qualified the subset exposed by the final firmware map and adopted by XNU.

The same boot accepted WindowServer's selector 5 with status zero. It
converted and submitted the first IOSurface to DPU. Three swaps passed
validation, then the DPU completion wait timed out and native retirement
stayed at zero. The on-device observation reported a corrupted upper
portion, a white middle and stale boot text below. After the first
submission, Metal call counts increased from 1,478 to 2,074 and the
sample recorded 123 allocations, 252 maps and 129 imports without errors.
The collected logs contain no A730 fault or reset during that progression.

The follow-up programs Cape's `CTL_PREPARE` and flushes the active
SSPP, mixer, CTL and DSI interface before `CTL_START`. It takes the real
ping-pong number from the live interface mux and owns the DT's level
MDSS interrupt for transfer completion. On timeout it records IRQ,
CTL, interface and SMMU state and retains the scanout backing. The
macOS sample records active WindowServer GPU clients, actual fence
counters and engine health alongside the framebuffer counters.

The `macos27-cape-dpu-irq-20261123-iIU7zl` trial matched INTF1 to PP0
and attached INTID 115. WindowServer supplied a linear view of `&w4a`
at offset zero and stride 8704. Four hardware transfers completed and
the original framebuffer retired all four before another transfer
timed out. The failed transfer had no pending CTL start, flush or
display SMMU fault, and produced no observed PP0 completion. The GPU
was healthy with one live WindowServer connection and all 404 submitted
fences completed. The kernel reported 10,894,295,040 managed bytes and
eight active CPUs.

The landscape retry reported a PP0 completion while INTF1 automatic
refresh was still enabled and the DSI0 command engine stalled with an
MDP FIFO underrun. WindowServer stayed connected and all 554 GPU
fences completed. No swap retired, and the screen held the boot text.

Before the first manual kickoff, the driver disconnects external TE and
disables inherited automatic refresh. It waits for the active frame to
drain and checks the Cape debug status across 25 ms before restoring TE.
The new transfer retires only after the command engine is idle and a
fresh stream0 completion is observed. If the stream0 latch is unavailable,
the driver uses a fresh PP0 completion paired with DSI idle. A timed-out
FIFO underrun can reset DSI0 once after PP0 completion and CTL scheduler
idle, then retry the same backing after checking the inherited stream
geometry and DSC state. Failed recovery retains the buffer and reports
the hardware state. Clean output and continued refresh require a new
device trial.

The `macos27-pong-dsi-underrun-20261123-E4XVkm` trial confirmed automatic
refresh drain and consecutive DSI0 stream completions. WindowServer
retired 1,633 swaps at the last sample, with 2,136 of 2,136 A730 fences
complete. The user saw the startup animation with a white overlay and
reported an automatic reboot. USB dropped at 16:44:32 CST, roughly eleven
minutes after Fastboot acceptance. REC retained the earlier console
snapshot without a panic record. The PMIC log includes a PS_HOLD hard
reset, with no retained evidence identifying its initiator.

The next candidate configures each qualified Cape mixer for an opaque
full-screen surface and clears inherited dim-layer bits when it takes
over scanout. It records the inherited blend settings and samples the
proportion of near-white and near-black pixels in six scanout frames.
This distinguishes a white layer already in the scanout buffer from
one applied by downstream display hardware. The kernel keeps bounded
console samples through 692 seconds after PID 1 handoff and records
native reboot requests and platform halt or restart entry in ramoops.
