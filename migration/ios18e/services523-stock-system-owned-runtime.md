# services523: unchanged native system and owned runtime staging

The latest user instruction expands cleanup to original files, including plist
resources, daemon jobs, launch caches, catalogs and preference seeds. IMS feature
adaptation is paused. Source work is uncompiled and no installation/boot occurred.

Removed the legacy userland builder and its launchd `__config` writer, original
job/cache/resource mutators, old native catalog/migration deferrals, USB/lockdown
policy writers, ringtone/resource rewrites and custom Apple preference seeds.
Removed obsolete22H374 orchestration/archive staging scripts and the unsolicited
native-feature-defaults configuration utility/job/cache writer. The exact deleted
source inventory stays local. Historical migration records remain historical.

`build-native-runtime18.py` builds only the own freestanding bootstrap at the
later authorized build milestone. `prepare-ios18e.py` invokes no compiler and
requires a fresh independent OS copy. `native_runtime18.py` admits exact owned
files under `/pong`, the standard Pong Metal bundle/policy alongside native
extensions and the standard IOAudio2 HAL under `/Library`. No Apple file is an
output. Existing bundle destinations are rejected. The on-demand REC updater
retains its genuine block transport but only stages those owned additions and
retires exact own files; old modified installations require a clean install.

The bootstrap now executes unchanged `/sbin/launchd`, without a copied/resigned
`launchd.ios`, original-system bind views, renderer/DYLD environment overrides,
feature-flag seeds or timezone rewriting. Its partitioned bounded manifests copy
only absent original restore Data-template entries, retaining native APFS owners,
modes and link owners. Native services own subsequent runtime state. No synthetic
migration/setup success is seeded. Real board RFS preparation remains separate.

The optional own LaunchServices consumer remains unactivated. Its direct
IconState writer and placeholder-directory mover are deleted. It can only request
original LaunchServices operations. The31 independent cellular components remain
unactivated and unchanged; they are not a prerequisite to this paused IMS round.

## Genuine boot contract

Original22G100 launchd at native0x10004b140 passes `rd=md0` to its helper at
0x100015e68, which uses `strstr`. The old `launchd_rd=md0` argument therefore
selected Restore. That sets the original boot-task skip state used with
`PerformInRestore`; the old writer compensated by editing two tasks. Removing the
misleading argument restores original cache-loader/usermanagerd task eligibility.
The builder rejects any later argument containing that ramdisk marker. Original
`hw.osenvironment` comes from the existing native kernel/DT `main` interface.
No native code or task bodies are patched.

The selected full-kernel profile uses the existing real read-only SystemOS root
union implementation, UUID/device admission, native union directory lookup and
statfs contract. This replaces host-written cryptex aliases and leaves OS and
SystemOS bytes intact. Full builds and boot packaging record/require the matching
namespace and actual volume UUIDs. Core references disable that mount feature.
Canonical cryptex paths and all native clients still need full source/runtime
qualification; selection is not proof that boot succeeds.

## Qualification and next work

AST/source/manifest/whitespace inspection is recorded separately. No tests,
compiler, linker, signing, signature execution, image hash/readback or device I/O
is part of this round. The legacy kernel activation/provisioning model, AMFI
policy, complete native mount/boot requirements and final whole-system audit
remain open. Do not infer hardware functionality or completion from deletions.

After completing cleanup/rewrite/audit, merge UniXNU upstream preserving dirty
work, then produce matched fresh inputs/builds, perform the authorized clean
whole-system installation and Data erase with a new actual Data UUID, and boot.
No intermediate partial migration build/boot is authorized.
