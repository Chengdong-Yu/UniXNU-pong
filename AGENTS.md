# Pong probe policy

- Optional probes must record PASS, FAIL, SKIP or RUNNING and return to the normal boot path. Never terminate boot with panic, halt or an unbounded loop to display a probe result.
- On failed prerequisites, log the reason and skip dependent MMIO/DMA work. Do not fabricate successful services, media or hardware resources to keep boot moving.
- Save bounded result snapshots through PongProbeRecord. The early panic hook must print completed snapshots before the real panic message, without allocating, taking registry locks or accessing hardware.
- Preserve real kernel panic handling and functional invariants. A failed optional probe does not authorize suppressing a genuine fatal kernel error.
- Keep Pong DT/hardware constants specific to SM8475. Refer to Sheng for implementation structure and adapt its SM8550 values before use.
- Prefer temporary fastboot boot for device trials. The user has also authorized entering Android to read partitions and clearing userdata/other required partitions for this port. Use that authorization when a concrete installation step needs it; verify target geometry and keep required boot/firmware backups before destructive writes.
- After completing a build and installing any matching runtime update, temporary fastboot boot is the default authorized next step. A later explicit request to hold a particular image takes precedence. Leave the device running after boot for the user's observations.

# Local build preference

- The user explicitly requested skipping image hashes, image audits and device image readback verification. Use `--skip-image-verification` for kernel/boot builds and the default non-verifying Pong userland workflow. Do not run verification or benchmarks unless the user asks.
- Keep generated candidates and runtime artifacts under `/Volumes/PongDev/build/servicesNN`, logs/install receipts under `/Volumes/PongDev/logs/pong/servicesNN`, and temporary task scripts under `/Volumes/PongDev/tmp/servicesNN`. Never write these into the user's Downloads directory.
- The user requested deleting superseded temporary candidates and logs. Retain current deployment metadata and required compiler/firmware inputs; retire the previous candidate after the replacement is deployed. Keep original project sources and user scripts.
- The user forbids full-system backups/captures. Use `scripts/update-pong-os-blocks.py` to read the unmounted current OS on demand and commit only actual native APFS write requests. Keep REC quiescent throughout. Never overlay stale host APFS metadata or restore the retired full-window sync workflow.
- DarwinBoot24 and the selected XNU boot_args ABI have a 1024-byte command-line array, including the NUL terminator. Keep the assembled ASCII boot command at most 1023 bytes. Shorten optional log filters instead of changing the ABI or silently truncating functional boot arguments.

# Repository layout

- This is the Pong SM8475 format 2 device repository, targeting native iPhone17,2 / D94AP / iOS18.6.2 / 22G100 / Darwin24 / arm64e. Sources live at the repository root and `drivers/` contains pinned driver submodules. Follow https://unixnu.com/zh/porting/migration and https://unixnu.com/zh/porting/device-repository.
- Keep the ARM64, SM8475, OS profile and board layers separate. The versioned SM8475 seed is under migration/format2/soc-seed; local overrides belong in ignored local.toml.
- Preserve community component identity PongPlatform24. Do not label the A730/QCA6490 implementation as the upstream A740/WCN7850 driver.
- Publish source/configuration/porting records only. Apple restore binaries, generated ABI dumps, firmware, userdata, credentials and build artifacts stay local.
- Record host build results separately from device results in porting.toml. A successful build or Fastboot command is not evidence of working Wi-Fi, PCM audio or buttons.
- Keep XNU_PONG_POWER independent of Wi-Fi. Shared RPMh/SMMU locks belong to PongPlatformResources, and Darwin24 links native4K helpers once through libPongSmmu4K.a.
- Native public prerequisites are pinned in configs/pong-native-sources.toml. Use scripts/fetch-pong-native-sources.py and ignored local.toml paths; do not reintroduce host volume paths into recipes.

# Current device trial recovery

- The user requested panic-only automatic recovery from the next candidate onward. Use `pong_panic_rec=1`; preserve the original panic capture and hardware recovery path. Ordinary capture/reboot timers remain disabled, and leave successful boots running.
- The user now performs all interactive device checks manually. Do not issue USB taps, swipes, wake/unlock actions, app-launch requests or automatic dialing. Capture boot logs and use the user's reported results to guide fixes; do not repeatedly request reproductions. Read-only retrieval of existing diagnostics remains authorized.

# Selected software identity

- Runtime presentation is iPhone 15 Pro Max / iPhone16,2 / D84AP / A3108, centralized in configs/pong-phone-identity.json. Preserve actual Pong serials, modem identity and physical hardware. The qualified22G100 restore/kernel ABI donor remains iPhone17,2/D94AP; keep that provenance truthful in build inputs and historical evidence.

- After recreating Data, select its actual new UUID before compiling the kernel. The boot builder must reject any kernel build record whose OS/SystemOS/Data UUIDs differ from the selected layout; copying a new ADT alone cannot update the compiled native Data mount target.

# Hardware implementation rewrite

- The user paused symptom fixes and requested migrating board-owned userspace hardware patches to the UniXNU/Sheng implementation path. Track every hardware area in `configs/pong-kernel-hardware-migration.json`; do not treat one migrated subsystem as completing the goal.
- The user's clarification gives Sheng precedence where an all-kernel design conflicts with upstream. Keep required upstream Metal/metal2vulkan frontends, audio HAL and native OS consumers at that boundary. Plist/resource configuration and charging sound do not need migration.
- Register real kernel providers and protocol completion/state paths before retiring the corresponding runtime workaround. No userspace model fabricated in the kernel, false readiness or synthetic hardware success.
- Automatic intermediate REC/Fastboot boots and passive captures are authorized. The user still performs interactive checks; do not simulate UI, launch apps, dial or send messages. Keep ordinary reboot timers off and panic-only REC enabled.

- Additional user rule: for cellular data, calling and VoLTE capabilities without an upstream implementation, an independent userspace service is allowed. Sheng remains the highest-priority implementation path. This exception does not permit modifying other userspace programs, injecting adapters, replacing methods or patching their images. Route the new service through genuine driver/native service interfaces and retire existing process modifications as replacements become functional.

- The user now requires each completed code migration to remove its superseded implementation before the next candidate boots. Delete the obsolete source/build/injection/packaging path and retire its installed runtime files/jobs in that same update. Do not leave dual implementations or a userspace fallback after completing the replacement. Build the replacement first, then boot with the old path already removed; record device outcomes honestly and fix the new path if a trial fails.

- User2026-11-13 forbids automatic reboot merely because USB is absent or initialization failed. Do not restore pong_usb_failure_rec or equivalent failure timers. Retain genuine panic-to-REC and explicitly requested reboot paths.

- User2026-11-14 authorizes explicit forced recovery restart for the USB/audio/Power repair cycles. Prefer the actual native requested restart and board reset path when available; this does not authorize a USB-absence timer or interactive phone automation. Preserve sync when the selected quick-reboot path can complete it.

- User2026-11-13 removed rootful and Sileo support. Do not restore writable-root upgrade exceptions, Sileo registration/setuid/spawn patches or optional ElleKit tweak loading. Native OS/SystemOS remain read-only; updates use the existing REC block writer. Preserve shared system libraries and Data.

- User2026-11-13 clarified that migrated hardware uses native clients. Prioritize the selected OS native family/client protocol and actual completions. Keep only Sheng-required frontend/HAL boundaries; an unused custom state service is not a replacement for native iOS integration.

- Follow the user-prioritized Sheng DEVELOPMENT policy for scheduler hygiene: selected native sched_preemption_disable_debug_mode=0, interrupt-masked-debug-mode=0 and validated validation_disables=0x11040. This disables development-only latency/poison measurements; keep actual lock/I/O timeouts, assertions, pmap and process-reference checks and panic recovery. Camera daemon remains disabled while no native camera transport is implemented; do not inject a camera prewarm shim.


- User2026-11-14 latest: after the currently running402 trial, do not boot
  another candidate until the remaining process injections are replaced at
  real kernel/native interfaces (or the previously permitted independent
  cellular service boundary) and their old source/build/bootstrap/runtime
  paths are retired. Keep the current phone running while doing source work.
  Compile and prepare changes without incremental partial-migration boots.
  Standard Sheng-required HAL/Metal frontend remains allowed. No software
  decoding overrides: begin actual Pong Iris2 hardware integration instead.


- User2026-11-14 latest steering: after completing the process-injection
  migrations, DO NOT boot. Audit source under userland plus all build,
  packaging, bootstrap and kernel-selection references for missed patches,
  remove obsolete paths, and leave the phone in REC. Continue source work
  and compilation only; no installation or temporary boot until a later
  explicit user instruction authorizes it.

- User2026-11-15 latest: finish the remaining migration source work before
  building again. Stop incremental builds during migration and delete previous
  uninstalled build products. Retain actual deployment/rollback materials and
  necessary source, compiler, firmware and selected link inputs. Existing build
  receipts are historical evidence; after product cleanup they do not imply a
  current installable candidate. The installation/boot hold above still applies.

- User2026-11-16 latest: concentrate each migration round on one remaining
  injection item and audit its actual replacement, old hooks and all active
  source/build/bootstrap/packaging/runtime references. The current item is
  libpong-ims18 (IMS/call integration). Record partial interfaces and remaining
  deletion conditions truthfully; finish its genuine native replacement and
  retirement before treating that item as complete. The build/install/boot
  holds above remain in force.

- User2026-11-17 latest ordering: finish the current518 round first. Then
  prioritize removing old process-injection code and all paths that modify
  original system userspace, rewriting their boot-required behavior at genuine
  kernel/native interfaces. Audit those source/build/bootstrap/package/runtime
  paths before proceeding. The user explicitly authorizes one full clean device
  installation and clearing Data after that prerequisite work, followed by
  merging UniXNU upstream updates. This supersedes the earlier installation
  hold only at that later audited milestone; it is not immediate deployment
  permission. Select the newly created actual Data UUID in all installation/
  kernel inputs instead of retaining the old UUID. The separate boot hold
  remains until an explicit later instruction authorizes boot. Preserve dirty
  source work and required deployment/rollback inputs; device clean installation
  does not authorize git reset/clean or discarding source changes. Complete
  remaining full-scope migrations; record unsupported hardware truthfully.

- User2026-11-17 correction supersedes the preceding order and boot hold:
  after clearing old injections/original-system-userspace modification paths,
  rewriting their boot-required behavior through genuine interfaces and auditing
  the obsolete paths, FIRST merge UniXNU upstream updates. Then prepare/build
  matching inputs, perform one clean whole-system installation, clear Data and
  boot. The user explicitly authorizes that startup. Use the new actual Data
  UUID consistently. This is conditional milestone authorization, not permission
  for an intermediate partial-migration build, installation or trial boot.
  Preserve dirty source work; no git reset/clean is authorized.

- Source retirement522 follows that latest code-clearing priority: the former
  AW/MCM validated-file-page instruction corrections, their DT table and their
  generic kernel text-rewrite hook are retired. Do not restore them merely
  because older records described them as Sheng exceptions. Native persona,
  container and boot-task resource interfaces remain; their functionality and
  the restored AW initialization behavior require honest runtime qualification.

- User2026-11-17 latest scope includes ALL original-system file changes, including
  launchd embedded configuration, daemon/cache/catalog/resource rewrites and
  seeded Apple preference overrides. Earlier plist/resource exemptions above
  no longer apply. Remove these paths and unused mutator scripts; preserve own
  services and standard native HAL/Metal additions that do not replace Apple
  contents. Rewrite boot prerequisites through genuine kernel/native interfaces,
  never by moving original-program byte edits into the kernel. IMS feature
  adaptation is paused. Continue the authorized order: purge/rewrite/full audit,
  merge UniXNU upstream preserving dirty work, matching build, one clean system
  installation with Data erased and a new actual UUID, then boot. No intermediate
  partial-migration builds or boots; no extra permission request at that milestone.

- The fresh native generation keeps the OS restore copy unchanged. Stage owned
  /pong additions and standard HAL/Metal bundles only on the ordinary SystemOS
  upper volume selected by the real read-only root union. The obsolete lower-OS
  on-demand updater is retired; the earlier reference to that script does not
  authorize restoring it or modifying stock OS files. Keep the no-full-backup,
  native metadata/geometry and matching actual new Data UUID requirements.

# Pong macOS 27.3 trial workflow

- User 2026-11-22: After a successful Pong macOS 27.3 build and Android v4 packaging, temporarily boot the new `boot.img` on Pong `dd72e429` by default. If the phone is in Recovery, save available pstore logs before switching it to Fastboot. Use `fastboot boot`, reuse the installed system and Data, omit `data-reset`, and leave the phone running for the user's on-screen checks. Record Fastboot acceptance, USB CDC observations and user-confirmed startup separately. Follow a later explicit hold or host-only instruction when one is given.

- User 2026-11-23: Before each temporary boot, use the USB serial console to request REC when Pong is running macOS. If REC is already active, start there. Always confirm `dd72e429 recovery` and capture available pstore logs before requesting Fastboot. New macOS candidates accept the newline-terminated command `reboot rec` on the Pong CDC console.

- User 2026-11-26: The previous boot-partition deployment was reverted. Use temporary `fastboot boot` for subsequent Pong macOS builds. Require a new explicit instruction for any persistent boot-partition write.

- User 2026-11-26: Keep the host-side CDC service enabled for automatic login to the Pong test account. Wait for the boot login UI and use the existing private host credential file for one attempt per boot. The user performs other interactive checks.
