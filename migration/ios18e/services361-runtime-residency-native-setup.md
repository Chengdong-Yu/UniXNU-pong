# Runtime binding ownership and native setup completion

The user still reports CloudGame freezing at its post-login Start Game screen, incorrect wallpaper/preview rendering and failed outgoing calls on360. Messages launch remains user-confirmed. Interactive checks remain manual; this candidate performs startup log collection only.

## Rendering

The production translator is updated from43d23081 to metal2vulkan7ef17497d3980a846d71f314feeb976fa7e0d242. The cumulative61-file Pong patch is rebased on that exact source and exported under patches/metal2vulkan/parity361. It retains the newer compiler source fingerprint, SCCP/dynamic-table lowering, attached-read faces, buffer binding retention (3b4112a5), shared residency ownership/listing (c1a55221) and allocation-free empty residency (9e3222d9). Runtime version0x50520361 and semantics version0x50532050 separate the new artifacts from older cached products.

Pong retains native4K/independent32-bit GPU VA, no-copy remap handling, memory/pass ownership, safe store-padding/turned-frame checks and actual fence/cache completion. The current runtime's new Result<Between,String> route is preserved; the existing safe tile-store padding path returns the real Unobserved route. No opaque/transparent substitute image, device recovery success or fake fence is returned. The incomplete NativeMetalPurge wrapper experiment was not included: all Pong resources must participate before that separate API can be ported safely.

Sheng1108068 and AdrenoMetal73d582fd4d5772b1f5fa83581a25077a16f2b6cd were reviewed. The existing exact22G100 limits, CI TYPE5/stitching/linked functions, optional writable compiler/pipeline cache and native iconservicesagent environment remain. The original job uses FORCE_SOFTWARE_RENDERER=0 and CI_ENABLE_METAL_GPU=0, as current Sheng; earlier software-only/lite-agent suppression is superseded. Both Pong accelerator services already expose the actual CP-ready/global-enabled development gate for all Metal clients, including iconservicesagent and poster extensions. Native limits, account, Mach endpoints and real rendering errors remain authoritative. Sheng's SM8550 registers/dual-ring electrical setup are not substituted for A730.

The360 CPU/GPU adaptive governors, pass autotuner, lowering/commit/pipeline-record policy, frontend and native174 arm64e Turnip are retained. The361 frontend is relinked against the new Rust archive with the mandatory PAC boundary rewrite:13256 BLR and2200 BR. This is host build evidence, not device rendering or performance qualification.

## Native outgoing call gate

The complete359 native call journal contains an earlier rejection than the apparent duplicate-UUID error: CommCenter reports `Device is in setup assistant, emergency calls only`, then refuses the ordinary dial. CallKit's later Code5 is therefore not evidence that the physical modem rejected this call. It is unsafe to waive duplicate UUID validation based on this journal, so it is preserved.

Bounded reads of the current real Data preference domains confirm that com.apple.purplebuddy contains migration/presentation state but lacks SetupDone and SetupFinishedAllSteps. The native Data seed uses O_EXCL to preserve existing files; the original template already contains the domain, so seeding cannot merge the setup completion fields. Skipping the SpringBoard setup screen did not update CommCenter's native setup state.

The existing root-owned board-defaults helper now has --finish-setup. Before the original launchd starts, bootstrap invokes it once when its separate completion marker is absent. It requires the actual22G100 mounted restore and the explicit pong_skip_setup=1 boot option. Following UniXNU's seed-data-skip-setup policy, it atomically merges SetupDone, SetupFinishedAllSteps, SetupVersion11 and daemonizeNeedsToRun=false plus the native mini-buddy flags into the existing mobile domains. All unrelated entries are preserved. The completion marker is committed only after both owned plist writes succeed; failure is logged and normal boot continues. Locale migration has its own marker and remains independent. No Apple activation ticket, modem registration, call UUID or successful Dial result is fabricated.

## Host and device evidence

Rust arm64e release/fat-LTO completed in12m59s. Native frontend/PAC boundary, bootstrap and board-defaults compile and sign with4096-byte pages. The matching361 plugin reuses360's published plugin/native Turnip and360's unchanged kernel/ADT27-component closure; no new kernel or UUID is claimed. Installation uses only on-demand current OS reads and actual native APFS write blocks, without a full-system backup or Data reset.

Device installation/startup outcomes are appended after the actual trial. CloudGame, wallpaper, native ordinary calling and keyboard behavior remain unqualified until actual manual observations; background idle app stacks do not establish a foreground GPU wait. Microphone/receiver remain incomplete and are not changed or falsely published by this update.

### Actual361 installation/startup

The on-demand update completed with45,830,144 changed OS bytes and248MiB of required reads. Data/SystemOS were preserved, tracking pending is null and the completed receipt is services361/os-native-update/installation.json. The reused360 kernel/image completed temporary Fastboot Sending2.689s /Booting10.177s. Native USB CDC and paired MobileDevice/syslog sessions returned successfully after a longer startup; no UI actions were issued.

The actual native log contains `com.apple.purplebuddy.setupdone` at19:20:34 and the physical IMS adapter reports primary model state1/voice1/transport14. This establishes that a native setup-completion event was delivered, not that an ordinary call connected. The reviewed startup capture has no new CP/SMMU fault, MadeBeforeRecovery or backboardd crash. CloudGame post-login rendering, wallpaper and actual outgoing calls were not exercised automatically and remain manually unqualified.

Existing unrelated startup failures remain: mlhostd cannot resolve group.com.apple.mlhost, and appplaceholdersyncd/replicatord plus gamed still report native container failures. They are retained as unresolved evidence, not hidden by disabling services or returning fake containers. No microphone/receiver success is claimed.
