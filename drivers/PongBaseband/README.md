# PongBaseband

Pong SM8475/X65 board backend for native iOS18.6.2/22G100, Darwin24,
arm64e and4KiB pages. Actual PAS/SMEM/SMP2P/GLINK/QRTR and IPA5.1/GSI3.0
transport connects to the original iOS IOABP/QMUX consumers through the
QcomBaseband AppleBaseband/PCIControl/channel protocol contracts. Board
firmware, MMIO, DMA and native ABI inputs belong to the device repository.

Real SIM identities, network registration, addressed WAN sessions and
bidirectional transport have device evidence. User382 confirms current
USB/baseband behavior. IMS registration and native VOICE state are distinct
from audible call media; microphone/receiver and reliable native call audio
remain incomplete. No identity, registration, packet, call or PCM success
is fabricated. EFS writes retain their boot-session RAM ownership policy.

Kernel VOICE client0x154 consumes matched real notification/query replies
and keeps bounded internal call metadata for the audio lifecycle. Missing
call-info remains unknown, distinct from an empty call list. This observer
never dials, answers, hangs up or sends SMS. The unused custom cellular
snapshot service was removed384; native IOABP/QMUX integration is the target.

Functional native-process compatibility still awaiting a genuine protocol
or upstream service replacement is tracked in the device migration matrix.
It is not claimed replaced by state publication. Routine packet/success
console tracing and retired diagnostic process helpers are removed; real
errors/counters and native kernel fatal handling remain.

Build through scripts/build-pong-ios18e.py in the device repository. Keep
native class identities and licenses. Upstream QcomBaseband by HoshinoYumeka
(chiba233) is pinned separately: https://github.com/UniXNU/QcomBaseband .
LICENSE.tqftpserv covers the attributed RFS portions. Firmware, calibration,
Apple images, subscriber identities and private generated inputs stay local.


399 distinguishes transient DMS DeviceNotReady52 from permanent RF failures.
The actual native ONLINE intent may retry at1s intervals within three attempts;
a real newly observed RF-ready edge can re-evaluate that intent. A later native
non-ONLINE request prevents further sends. Actual operating mode, registration
and WDS addresses remain remote results.397/398 transport/SIM/ABM ready evidence
does not establish current registration; the user reports cellular unavailable.

## Native equipment property, source candidate407

The AppleBaseband-class service uses the native service name `baseband` and
property `device-imei`, as read by the selected original MG registry path.
Only a matched real DMS GetIDs reply can publish a validated fifteen-digit
value; linkdown removes it. Value-change notifications run outside the QMUX
gate. The previous custom property alias and native-client identity
trampolines are retired. The original CT equipment IPC branch remains under
migration/qualification. No device trial was run: installation and boot are
held by the user.

## Native PDP publication, source candidate409

PDP interface initialization now retains completed allocation, attachment,
IPv4/IPv6 plumbing and BPF stages across failures. It reports completion
only after all four real raw-IP interfaces are registered; retrying does
not allocate another interface or replace a lock used by an attached one.
Incomplete preparation retries at most once per second on the MPSS owner.

The native PDP manager and AppleIPAppender are fully prepared before the
board or QMUX channels are published. Their synchronous IOKit registration
finishes first, so the original data client can discover its provider on
channel arrival. Any preparation failure releases the unpublished service
set and leaves publication retryable. Link state still requires actual
WAN readiness and matched WDS state. Unsupported QoS/offload operations
retain their errors; no empty successful operation is introduced.

The corresponding client null-owner guards and failed-init destructor
replacement are removed from the device repository's userland sources.
This changes the provider contract and ordering, without patching the
original ApplePDPHelper image from the kernel. The complete409 source
kernel compiles; no installation or device qualification has occurred.

## Native subscriber consumers, source candidate416

The original CT subscriber request/proxy, DMS query, SIM/PBM record discovery
and MSISDN event paths own number and record state through the real QMUX
channels. The custom PongModemMSISDN property and its dedicated poll/callback
are retired with the old native-client number adapter. A separate DMS string
no longer creates an apparently read/present SIM record or clears an IPC
error. Native QMI requests/replies and actual empty/unavailable results remain.
The full arm64e source kernel compiles; actual displayed number, calling and
subscriber behavior remain unqualified while installation and boot are held.

## Native signal consumers, source stage442

The old registry-only display sample and its dedicated GetSignalInfo poll are
retired with the corresponding original-process signal replacement. Native NAS
QMUX requests, reply ownership and subscription routing remain real transport
operations; they no longer copy samples into a second custom display property.
The independent service's owned NAS/UIM observation and original native response/
notification factories supply the replacement source boundary. Internal VOICE,
serving-system, modem boot and real error/lifecycle handling remain required by
their remaining consumers. Current source is uncompiled by the user's full-source
migration build hold; native client/hardware qualification and coherent service
ownership are still pending. No device operation ran in this stage.


## IMS process-path retirement, source stage519

The device repository retires the old original CommCenter IMS/call patch library
and its source/build/selection paths. Its only-consumed-by-hooks PongIMS registry
publisher and dedicated PongModemIms18/33 QRTR bind/subscription/poll/settings
owner are retired here as well, including the old pong_ims boot setting writer.
Actual native client QMUX/QRTR traffic, PAS/RFS/firmware boot, UIM/NAS/PDP/WAN,
internal VOICE audio lifecycle and separate DCM transport remain. The own native
cellular service sources have their actual independent IMS clients but remain
uncompiled and unactivated. Removing old patches does not complete calls/SMS,
native service ownership or hardware qualification. No device operation ran.


## BBU/context/RFS process retirement, source520

The device repository removes the original CommCenter BBU done/context blocker/
Apple refs capability/FSModule code patches and their runtime selection. Actual
modem MDT/AOP/PAS4/SMP2P/QRTR and RMTFS/TFTP ownership remains in the kernel.
Its RFS prerequisite now requires actual native Data/seed/marker VFS evidence,
rather than a regular marker alone. Missing input leaves optional modem startup
unavailable with real errors; it does not manufacture Apple updater or activation
success. The separate activationFrame legacy provisioning model still requires
final audit before deployment. Source remains uncompiled and device-unqualified.

## Kernel activation model retired, source stage524

PAS readiness no longer supplies BSP activation/provisioned/SIM-accepted states.
The subscriber identity observer and its dedicated ICCID/IMSI EF polling are
retired. Unsupported activation and carrier-file/configuration operations retain
real protocol errors; discarded carrier payloads no longer receive success.
Actual CardStatus, native ONLINE intent, runtime primary-GW controls and physical
QMUX/QRTR/PAS paths remain. A submitted UIM control is not retried after a missing
ACK. Source is uncompiled and device behavior remains unqualified. IMS adaptation
is paused under the latest user instruction.

## Nonexecuting Apple loader retired, source stage527

Only genuine qmux1/qmux2 channels are published. Software PBL/Sahara HELLO,
register/profile and discarded Apple download success paths are removed; actual
MDT/PAS remains the firmware owner. Native clients receive genuine absent or
unsupported loader results. The obsolete software profile-chip build input is
retired. No original client file or method changes; IMS adaptation is paused.
