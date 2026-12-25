# Retire final UI and exec injection521

This round removes the last selected original-process injection, the Preferences
MobileIcons scaling trampoline, and the kernel process-specific library insertion
engine it used. Current source selects zero bootstrap injection rules and has
zero patch-site files under userland. This does not prove that every original
userspace code/file-page modification or legacy kernel policy has been cleared;
those paths require the final audit before upstream merge and deployment.

native_icon_scale18.c selected only original22G100 Preferences and replaced a
MobileIcons entrypoint after UUID/prologue checks, writable private code pages
and a trampoline allocation. It constructed an alternate explicit Metal CI
context and fell back to the original scale helper on failure. The source is
deleted, along with compile_ui, helper output metadata, active preparer mappings,
legacy prepare/refresh packaging and the refresh_ui command. There is no boot-
required operation in this image-scaling replacement to transplant into XNU.
The original MobileIcons/CoreImage code resumes its own choices and errors.
Actual Apple2/backend feature support remains incomplete and no family support
bit, software decoding override or new original-process method change is added.

The last bootstrap adapter table, kern.exec_inject writer and call are deleted.
Init still performs actual Data/RFS preparation, native firmware namespace setup
and exec of original launchd. Own helper and standard native HAL/Metal frontend
builds remain. Retired runtime names include the install/build/previous-library
aliases. Exact generated build/overlay/legacy Data-template output cleanup and
mounted-system retirement are selected; stale intake is rejected before device
I/O. No actual build, staging/update, installed library change or phone operation
ran now. Old installed402 evidence does not imply that this source retirement
has reached the device.

The selected base XNU patch no longer adds the injection configuration buffer,
lock/sysctl, executable-name matcher, DYLD_INSERT_LIBRARIES construction or
environment-vector addition in kern_exec. Both successive capacity patches
are deleted from source/series/manifest. The same exec customization also
contained optional HackiOS applog stdout/stderr redirection and automatic
OS_ACTIVITY_DT_MODE insertion. Those helpers, file-action wrapper and environment
addition are removed together. A retained legacy boot recipe no longer supplies
their obsolete arguments. Original ordinary exec arguments/environment and file
actions remain; actual kernel/PID1 boot preparation is separate.

Four purely additive exec hunks were retired. Remaining hunk extents are
recounted, the base patch parses as a unified diff, and all eight remaining
kern_exec hunks match and replay against the selected original XNU source in
memory. The replay contains none of the retired insertion/applog symbols or
environment strings. This is bounded source-contract inspection only: it does
not mutate the actual kernel tree, compile, execute original code or verify an
image. Real final series application/link/runtime qualification still belongs
to the later matched build after source audit and upstream merge.

Existing development AMFI/dyld native policy is explicitly separate. Its
current flags also cover own native Metal/audio bundle loading and have not
been silently relabeled as retired. Their remaining permissions and all other
kernel original-client compatibility choices require final review. Likewise
adapt_launchd, retained original code/file-page corrections and the legacy
activationFrame provisioning/acceptance model remain audit targets. Two user-
prioritized Sheng page corrections stay transparent until resolved. Deleting
the bootstrap engine is not a claim that these remaining paths are unmodified.

Full native cellular service ownership, calls/SMS/carrier/media, actual Apple2
GPU features and other unqualified hardware remain in the full goal. The own
service sources continue to use actual protocols/errors and stay unactivated;
no competing native port or QMUX takeover is introduced. Unsupported results
cannot be replaced by synthetic readiness merely to complete the purge or boot.

Focused and full source audits check deleted sources/aliases/build/preparer/
legacy packaging, zero rules and code patch sites, selected base/capacity patch
retirement, exact ordinary exec replay, real bootstrap/RFS/firmware consumers,
and all prior independent native service/card/call/WMS/WDS cleanup contracts.
Inventory is31 components,68 recursive code files and703 manifest paths with
none missing. One old rule retires in this round; no runtime injection rule or
userland patch-site file remains. All798 deleted uninstalled products remain
absent and no current build candidate exists.

Only source/ABI, AST/JSON/TOML, patch parsing/replay, lexical, reference and
whitespace inspection ran. Source is uncompiled/unlinked/unactivated and runtime
unqualified. No tests, MIG, compiler, linker, signing, original iOS function,
native/modem request, phone operation, installation or boot ran. Complete the
remaining original-userspace/kernel-model/obsolete-path audit and any genuine
boot-required rewrite, FIRST merge UniXNU upstream while preserving dirty work,
then build matching inputs and perform one clean whole-system installation,
erase Data and boot as explicitly authorized. Select the new actual Data UUID
consistently. No intermediate partial-migration build or boot is authorized.
