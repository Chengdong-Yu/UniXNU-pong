# services316: native outbound boundary, GPU fault and LPI input state

PongSM8475/A730/WCD938x, native iPhone17,2 iOS18.6.2/22G100 arm64e.

## User/device315evidence

User confirms signal bars now display; phone still ends immediately. Real NR
measurements now reach SpringBoard with fresh samples; keep that fix. Physical
IMS registration/voice/SMS2 and native TU supported/enabled/available1/1/1 are
necessary states, not a successful call. The latest native CLM disconnect has
unknown cause/modemErr0 and no proven wire Dial response. Observe the original
22G100 kCallModelDial synchronous RPC result (CoreTelephony UUID075772c9..., entry
offset0xe18d0, measured prologue and seven register arguments), and the exact
CTMessageCenter sendSMS:withMoreToFollow:trackingID: two-int result. Preserve all
arguments, outputs, errors and routing. No outbound operation is generated, and
no recipient/number/message body is recorded. Observers are bounded diagnostics
until the rejecting boundary can be repaired; they are not a call implementation.

315actual microphone still104READ_DONE/4800samples, allzero. Original pinctrl-lpi
clears inherited output enable and drive fields when applying the active2mA/input
state. Local code only replaced mux/pull, potentially leaving the data lane driven
by a prior GPIO state. Apply the original field clearing/direction-control value,
and record before/after data1 pin state. Keep originalboardpins0/1/2/14,function1,
keeper,slew1 and the strict nonzeroPCM/stop qualification. Do not claim this is the
last physical capture issue until actual samples show it.

## GPU/backboardd fault

315console recorded actual SMMU FAR0x104dd33c0 (above physical32bitGPUVA), followed
by backboarddSIGSEGV and SpringBoard's runningboard termination on display-server
respawn. Its actualbacktrace is tu_cmd_render<chip7>, tu_cs_reserve_space then
store through null cs->cur after the GPU was poisoned. Original failure remains;
add render-boundary device-lost/record-error propagation to avoid continuing that
recording after the device was lost. No fence or GPU success is fabricated.

The newly merged frontend had forced experimental NATIVE_METAL_FLOW bits7. The
publishedGPUguide keeps these experimental placements opt-in for the target.
Restore default0 on Pong while retaining the implementation for qualification,
normal GPU rendering, the established frontend encoding worker, shader cache,
GMEM policy, processVA allocator and safe command-buffer cuts. This is not CPU
rendering or a system-version rollback. Device stability still needs observation.

## Latest upstream merge

Refetched origin/main13d0779 and merged it into the existing core branch as
02a0023, preserving PongPlatform24 and existing localdriver changes. Exact new
coreGPUgitlinks are recorded locally in core-source-pins.json. Apply the original
IR3 fragment-constant pipeline-space patch, which leaves room for other stages
and avoids the expensive safe-constlen variant. Retain the original upstream
restart patch as integration input; it is NOT enabled by pretending the current
A730 kernel already restarts/replays jobs. The board still needs realrestart/
failed-job semantics before keeping Vulkan resources after a hardwarefault.

No tests, benchmarks, image verification or fullsystembackup. Host builds, actual
changed-block installation and actual device outcomes are separate evidence.
Finaltrial stays running; no ordinary/panic reboot timer. Calls/SMS/recording and
fault recovery remain incomplete until actual outcomes prove otherwise.

Host kernel and final native outbound/radio adapter compiled; freshPACclosure
27components/0unresolved. Native arm64e Rust release/fatLTO completed9m20s;
PACcallback rewriting retained12901blr/2177br sites. Turnip with the newIR3
constant-budget and device-error boundary compiled. Installed43552768actualOS
bytes after231MiB on-demand reads, preservingData/SystemOS and userpreferences.
Actualdevice outcome remains separate from installation/hostcompilation.
