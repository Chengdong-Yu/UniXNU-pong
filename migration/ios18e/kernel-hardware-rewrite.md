# Native hardware implementation rewrite

The user paused symptom-by-symptom fixes and requested the UniXNU/Sheng
implementation path for every board-owned hardware adaptation. A later
explicit clarification gives Sheng precedence where an all-kernel design
conflicts with its architecture. Plist configuration and charging sound do
not need migration. The scope and remaining paths are tracked in
`configs/pong-kernel-hardware-migration.json`; no component is complete from
source compilation alone.

Hardware MMIO, firmware, IRQ, DMA, queue/fence completion, hardware state and
control belong to kernel services. Metal's upstream frontend/compiler and
CoreAudio's required HAL remain at the boundary Sheng actually uses. Native
preflight and configuration tasks are not silently described as kernel code.
For unsupported OS components, first establish the native provider, protocol
and resources, then remove the corresponding runtime hook. Never turn an
unimplemented device into a successful software reply to remove a hook.

The first concrete replacement is Goodix/PMIC input: native kernel
IOHIDDevice reports replace backboardd's virtual HID providers and /dev input
readers. Use real22G100 IOHIDFamily ABI/PAC signatures; do not copy iOS17
addresses, Novatek geometry or SM8550 MMIO. Preserve frame consistency,
contact IDs/lifts, edge gestures, physical power/volume keys and native sleep.

Keep the current functional baseline while each replacement is compiled and
device-qualified. Preserve Data, native USB pairing, WiFi, playback/video,
Glyph, keyboard, real cellular WAN and SIM/identity. Microphone and voice media
are currently unqualified; replacing hooks must not manufacture PCM or call
success. Final completion requires actual behavior at least equal to the
baseline across every listed path, with no remaining board-owned workaround
that violates the clarified upstream architecture.

## Kernel input implementation370

The userspace native_input18 provider and its build/constructor hooks are
removed. The new target's pong_input.c no longer exposes character queues;
Goodix and PMIC changes feed the owned kernel transport. A Goodix complete
frame commits once after all ID updates/lifts. Sink unregistration drains
callbacks before releasing the endpoint context.

The native report path preserves Sheng's descriptors, ten stable IDs,
explicit lifts, confidence flags, collection dispatch and consumer key bits.
Pong supplies its actual1080x2412 geometry and original sensor timestamps.
A typed IOHIDEventDriver subclass marks real edge contacts. It uses normal
compiler-authenticated inherited calls and an owned signed vtable; it does
not replace another live object's table. Its personality matches only the
Pong Goodix product. Original native event dispatch and errors remain.

Public IOHIDFamily2115.140.4 declarations are compiled for arm64e and checked
against the actual22G100 retained family: IOHIDDevice207, IOHIDEvent37,
IOHIDEventService219 and IOHIDEventDriver220 signed method slots match.
The selected image's appendChild load independently checks the child-array
field used by the event declaration projection. Parent class sizes are
checked again before runtime publication. Standalone native archive builds;
final kernel and actual device behavior are still pending qualification.

An edited late source patch exposed unsafe incremental patch application:
the shared fuzzy fallback could reverse the cumulative patch when old late
edits remained. The native build now regenerates declared patch targets
inside its generated XNU cache when inputs change, and only applies forward.
It does not reset device/driver worktrees or back up the phone filesystem.

## Actual370 trial

The matched27-component image booted to real userland. Native USB pairing,
session and diagnostics all returned0, but both new input class queries were
empty. Rebooted explicitly toREC after the passive captures. Actualpstore
shows the native-family load gate failed with dc00800a while loading a
nonexistent separate IOHIDEventDriver kext. The Device/EventDriver/Event
parent object sizes passed. Native registration instructions independently
show Device208, Service200, Driver264 and Event80bytes, matching the selected
interfaces. Root and cache mounts completed; no root timeout recurred.

The next candidate removes the unsupported separate-bundle requirement.
Both product-scoped personalities use the real classes already registered
by IOHIDFamily, so PMIC consumer reports do not depend on that missing
codeless bundle either. This remains a real kernel-service implementation;
there is no restored userspace virtual-input fallback. Device input remains
unqualified until actual attachment and behavior are observed.

## Additional service rule

The user permits independent userspace services for cellular data, calling
and VoLTE features for which upstream has no implementation. Sheng remains
highest priority. The exception does not allow modifying other userspace
programs, injecting runtime adapters, replacing their methods or patching
existing images. Kernel hardware and genuine native service contracts remain
the integration boundary. Existing in-process telephony workarounds are
pending retirement, not grandfathered in as independent services.

## User371 input result and372 volume/audio migration

The user confirmed physical power and touch work on371, but volume keys
produce no visible response.372 preserves those working device contracts
and adds a separate standard Consumer Control application/report4 for
volume up/down. The shared real PMIC sample reaches both independent
registered sinks; separate physical-source timestamps prevent a button
from replacing a touch frame's IRQ time. Native report result and physical
volume press counters are registry values; no synthetic presses or direct
SpringBoard volume calls are introduced.

Audio's current IOAudio2 gain/mute controls, stream start/stop and S16-to-Q31
conversion already execute in the kernel. The standalone audio-route
program selected defaults in a separate HALS instance and could not prove
or own audiomxd's hardware route. It is removed with its build, packaging
and launchd cache references. Existing IOAudio2 Speaker/Receiver providers
and native CoreAudio routing remain. The on-demand updater retires that
exact obsolete root-owned helper/job. HAL's required upstream boundary and
codec/clock integration remain explicitly pending, not reported complete.

371's native registry confirms NativeHidInput and product-scoped
PongHidEventDriver attach, with Built-In and DeviceOpenedByEventSystem true
on the physical-key source. The user separately confirmed power and touch
work. Volume has no response, so the input area remains partially qualified.
372 compiles and links successfully with a dedicated volume consumer path;
its device behavior remains pending. GPU/cellular/baseband/audio and all
other areas in the matrix remain part of the original active goal.

## Kernel audio contract373 (source in progress)

The native audio service previously exposed only control/playback memory
and rejected input selectors even though the kernel capture engine exists.
It now exposes input memory only after the actual InputReady state, forwards
native input start/stop to the real graph worker, and owns separate request
bits for native IOAudio2 and the upstream HAL path. Closing one consumer
cannot stop the other's capture. UserClient changes serialize per-client
state; DSP callbacks still do no waiting. The capture timeline anchor follows
the same real host clock as its frame positions. No unqualified input device,
zero PCM success or fake hardware mute is published. Codec/clock boundary
replacement remains pending; this native contract alone does not fix the
physical zero-sample microphone route.

## User372 qualification and legacy PCM retirement

The user confirmed372 volume and audio work. Native IOService plane shows
three active NativeHidInput and three PongHidEventDriver services, plus two
active IOAudio2 output devices. The selected UI library contains no input
publisher; only real hardware reports feed the kernel path. Input migration
is now device-qualified for the user's stated power/touch/volume functions.

The kernel publishes native Speaker/Receiver, sets NativeOutput, and handles
its IOAudio2 control/ring path. The old PCM HAL hides itself whenever that
state exists; it cannot be the current playback route. The superseded
PongAudioPlugIn.c/PongAudioRoute.h are deleted with their build/staging
requirements. native_audio_services18.py retires only actual root-owned
org.unixnu.pong.audio bundles at known Pong HAL/staging paths. Apple codec
and audio system bundles are preserved. Existing software codec and clock
adapters are explicitly pending migration, not removed as if already replaced.
The user confirmed playback, not microphone or modem voice audio.

## Retirement gate

The user requires deleting each superseded implementation before booting
the candidate that completes its code migration. Remove its source, build,
injection and packaging references, plus installed files/jobs, together.
Do not keep a dual implementation or userspace fallback after completing
a replacement. Runtime failures are repaired on the new path; successful
compilation is still separate from actual device qualification.

The user confirmed current373 audio and physical keys work. This follows
the actual removal of the staged legacy PCM HAL before373 boot. The overall
audio area remains unfinished because software codec/clock adapters and
physical microphone/modem-voice routes remain explicitly tracked.

## Native USB interface transition (host evidence)

The selected22G100 kernel contains AppleUSBXDCI, IOUSBDeviceFamily and
AppleUSBDeviceMux. Sheng's24A446 reference has280 controller slots; the
selected native controller has273. Direct use of that newer layout yields
81 signed-slot differences. The source derivation finds exactly one ordered
alignment of all native slot discriminators to the upstream declarations;
seven newer virtuals are absent. It derives the actual class registration
size0x2440, regenerates the273-slot interface, compiles it and checks every
native signed slot again. No foreign address, object size or MMIO value
becomes a binding. The native abstract target comes from the independently
qualified selected-family IOHIDDevice table, not a guessed repeated function.

This is a signing/layout reference, not a claim that every opaque method's
semantics are understood. Native register-map fields, reset/parameter
callbacks, DMA coherence, IRQ ownership and Pong PHY integration remain
required before publishing the controller. No native USB trial or removal
of the still-needed current mux has happened in this phase. Once the
replacement code is complete, its old path will be removed before that boot.

## Native controller implementation374

PongUsbNative.cpp now implements the selected native AppleUSBXDCI subclass,
real register/IRQ provider, actual PMIC cable policy and native class loading.
The driver uses current Pong rail/repeater/eUSB2 code and shared ownership
locks. Native-controller parameter/read/write/map fields are derived from
actual22G100 code and checked before binding. The superclass declarations
inherit real kernel IOService methods directly; the closure guard caught
and prevented an invalid original-kernel thunk before any device write.

Stage1 SID0 maps only the actual loader-owned XNU RAM banks with WB/inner
shareable attributes. Full aligned regions use blocks, boundary fragments
use4KiB leaves. The inherited core/event DMA are halted first. Page tables
are retained when hardware retirement is uncertain. Native USB now owns all
endpoint/protocol/Mux processing; the old device/CDC/socket transport and
userspace Mux executable/build recipe are deleted. The old IOKit match
redirect is removed and no longer interferes with native class discovery.

Before the candidate boots, native_usb_services18 restores the original
matching22G100 lockdownd and removes the old Mux executable, launch job and
cache entry. The unused native-binary patcher is also removed. Configuration
still ensures the real daemon runs as root with its original sockets/TLS.
General MobileGestalt/software identity adaptation is a separate unfinished
area; it is not silently described as a migrated USB protocol implementation.

Native paired OS restart requests use the board's explicit-reset path with
pong_restart_rec=1. This performs the real PMIC/IMEM REC selection at restart,
adds no timer and leaves successful boots running. New passive observation
uses Apple's paired syslog and diagnostics services. Parent/API compilation
and full kernel linkage are host evidence; actual enumeration, pairing,
transfers and reconnection remain unqualified until the device trial.

## Actual374 USB and key follow-up

The user confirmed374 reached the desktop but USB was unavailable and
Power occasionally failed. ManualREC retrieved the actual pstore. Pong
PHY/rails completed; identity-map programming reached bank73/slot4 with
seven page tables and9728MiB of owned RAM, then final readback rejected
it before native-controller publication. No native USB enumeration or
pairing was observed. This is a failed trial, not a device-verified migration.

375 applies the same narrow readback rule as upstream ArmSmmu4K: the
written ASIDPNE hint may read clear. M, fault recording, TTBR, attributes,
TCR and actual SID/bank ownership still have to match. Only the documented
TCR2 TBI bits may read set. Raw final control values are included in the
bounded failure/result line to distinguish a real enable failure.

The PMIC producer previously entered the HID workloop synchronously and
allocated/report-published properties for every edge.375 keeps actual
frames in an owned bounded queue, wakes an independent native workloop,
and reuses a preallocated report buffer. No per-press registry allocation
or native event processing blocks PMIC sampling. Real press/release order,
source timestamps and native error results remain; no generated key or
user-process hook is added. Temporary report refusal retains the actual
frame instead of committing its state before successful native handling.

USB prerequisite and native bus failures return from the optional worker without requesting a reboot. User2026-11-13 removed the trial-only USB failure recovery path. Genuine panic recovery and explicitly requested native Restart remain separate.
