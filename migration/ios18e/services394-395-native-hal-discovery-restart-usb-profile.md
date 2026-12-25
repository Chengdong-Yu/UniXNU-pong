# Native HAL discovery, requested recovery and USB configuration394–395

393's actual native route consumer stops at physical-device discovery with
BadObject, before any connected-port transition or StartIO.394 adds exact
native Speaker/plugin UID matching through the original system device list
and chooses the port type from the actual transport. Its HAL build and
1900544-byte on-demand update complete; it truthfully reuses final393 kernel,
bindings and boot namespace. The user still reports failure. Paired native
syslog retrieval works; VirtualAudio reports not-initialized during startup,
so a successful HAL open alone does not establish embedded output routing.

Comparing the previous native route consumer identifies a missing fallback:
embedded iOS may hide physical driver devices from the system aggregate
list.395 queries the actual standard HAL plugin through the native pibi
translation and asks its original device list for global object IDs, then
validates the exact owned UID. It never substitutes local kDevice=2 for a
system object ID, selects an arbitrary device or fakes a route response.
The normal HAL/native connected-port/route APIs remain authoritative and no
native method, instruction, import or callback is modified. Physical PCM,
clock, gain, amp and DSP ownership stay in the kernel. Audible speaker and
native volume still need device qualification; microphone/voice remain
unqualified. Further migration stays behind the user's three priorities.

USB has actual Pair/StartSession, paired TLS peer-key validation, native host
record save, diagnostics IORegistry and AFC directory-read evidence. However,
the current USB descriptor uses a36-character platform UUID while the native
server returns a40-character placeholder UID. This is not full Finder/client
compatibility. Native USB initialization source still forces the earlier
standardBringup configuration and manually republishes that personality.
Current UniXNU QcomDwc3 instead supplies configuration-string standardMuxOnly
and leaves description creation to original configd/USBDeviceConfiguration.
395 removes that bring-up override/personality at the kernel provider and
uses the upstream normal configuration path. Selected22G100 controller ABI,
real Pong PHY/session/DMA ownership and genuine client responses remain.
Native identity prerequisites must be derived from the actual board and
selected software profile; no donor device identity, Apple certificate or
attestation result may be generated. This migration is not yet device proof.

Actual diagnostics Restart returns Success but393 native shutdown stops in
root filesystem unmount after Data/SystemOS have unmounted. The requested
PE_halt_restart callback is never reached.395 uses the already selected
board's synchronous RB_QUICK recovery path for an explicit ordinary native
Restart when pong_restart_rec=1. The selected XNU quick path still calls
sync unless the original caller explicitly supplied RB_NOSYNC. No timer,
missing-USB trigger or unsolicited restart is created; panic and halt cases
retain their original paths. This matches the existing Sheng-derived board
restart consumer's RB_QUICK use and does not alter filesystem or lock failure
results. Reliable REC transition remains a separate device qualification.

393's independent PON/GPIO observation recovery and native GIC owner contract
remain. Standard clients and unchanged OS consumers are the target; no legacy
PCM/USB daemon or injected clock/power fallback is restored. No full system or
Data backup, Data reset or UI/dial automation is performed.


## Actual395 device result and396 HAL follow-up

395 final full kernel and31-component native closure compile with0 unresolved
imports. The matching temporary image boots. The on-demand OS writer commits
1,908,736 bytes with254MiB of reads and no system backup or Data reset.

The native server now returns a25-character identifier matching the USB
serial descriptor. The actual board serial/SoC serial remain private; the
D84 USB software profile comes from its matching22G100 BuildManifest.
The existing genuine pairing keys are retained and the normal host record
is saved under the server's current identifier. Unmodified MobileDevice
ValidatePairing, StartSession, native diagnostics start/send/receive all
return0. Native AFC starts and reads its directory. This establishes more
than enumeration; it does not establish unrelated services or audio.

An explicitly requested native diagnostics Restart returns Success and
actually reaches REC. Retained kernel shutdown output contains Quick reboot,
MAC Reboot and native-explicit-restart/logs-committed-reset result0. Native
Mux reports22,543 reads/22,655 writes with0 errors before orderly shutdown.
No USB-failure timer, UI actions or unsolicited recovery was used.

395's own HAL log confirms factory/initialize0 and advancement past physical
device discovery. It stops at route-virtual-device/BadObject. Source review
shows the failed public VirtualAudioDevice_Default UID translation is not
used by any later route operation.396 removes that redundant gate: actual
physical device UID/alive/transport and owned connected-port checks remain,
and the unchanged native MediaExperience function obtains its own initialized
VAD and returns its real route status/reason. No VAD ID or success is invented.
The396 standard HAL compiles; its device result remains pending. It reuses
395's qualified kernel, closure, boot image and namespace, with only a HAL
runtime update. Speaker StartIO/audibility and physical Power reliability
remain unqualified; microphone/voice migration is still incomplete.


396 device outcome: the user reports an early startup stop. The recovered
console is pre-launchd at OS APFS checkpoint1538/root UUID discovery, with
native USB startup prerequisites subsequently unavailable. The same395
kernel/image had booted on the prior trial; the396 HAL does not execute at
this early phase and therefore is not qualified. Follow-up source repair
and native root functional-read evidence are recorded in
services397-ufs-descriptor-lock-boundary.md. Do not describe396 as a working
speaker or stable boot.
