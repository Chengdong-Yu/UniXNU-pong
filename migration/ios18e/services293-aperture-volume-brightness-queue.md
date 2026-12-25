# Native system aperture, physical volume events and brightness queue

User confirms no Dynamic Island during music/timer activity. Preserve
qualified cellular data, the native cellular button and real phone number.
Current native system is22G100 arm64e/PAC on Pong SM8475.

## Brightness: correct the introduced queue reentry

The subsequent actual report backboardd-2026-11-11-191753.ips identifies
__DISPATCH_WAIT_FOR_QUEUE__ via CBDisplayContaineriOS.copyPropertyForKey:
called by brightness_native_telemetry. The first shape guard introduced
a synchronous container read while already executing within that container's
brightness commit queue. This is a real adapter bug, not evidence that the
native telemetry exception was fixed or that the GPU caused the restart.

Remove that property read and every other container reentry from the
optional telemetry wrapper. This exact native build and actual Pong panel
lack the Apple photometry dictionary required by the reporting entry.
Omit only that report, without producing zero/fake metrics. The brightness
setter, slider, native curve, power logic and fatal handlers are unchanged.
Install the telemetry hook independently of the earlier private curve hook:
ObjC classes and real panel service publication can lag the dyld callback.
Use bounded main-queue retries and explicit qualification-stage reporting.
Do not let an already-installed curve hook skip telemetry installation.

## Missing real Dynamic Island controller

Original SBSIsSystemApertureAvailable (SpringBoardServices UUID
919187a287db3063b01dbba94833cde8, relative0x3004) separately caches the plain
DeviceSupportsDynamicIsland question. SBSystemApertureController.init returns
nil when this predicate is false, even if the typed MG visual getter is1.
The actual embedded scene/delegate existed, but its controller was nil.

Under the existing explicit root-owned visual-feature policy, handle the
plain question and enable this exact cached visual-availability predicate
with UUID/prefix/page checks. Keep native controller construction, active
scene selection, rendering, activity registration, gestures and animation.
No fake activity or forced screen-on overlay is created. The existing
main-display fallback only returns an actual embedded-scene controller.

## Physical volume keys

Route actual PMIC up/down transitions through the same built-in Consumer
HID event path used by the working lock key. Previously an available raw
UserDevice report sink swallowed volume transitions before this native
path; its enqueue result did not prove system volume/HUD delivery. Retain
raw reports only when real virtual-event dispatch fails, avoiding duplicate
volume changes. Retain releases, physical timestamps and native long-press
handling; give the actual key reader interactive QoS. Observe at most16
calls to the original native SBVolumeControl handler without replacing its
volume, mute, category or HUD policies.

## Actual IMS progress and limits

Services292 successfully bound both physical IMS/IMSA endpoints to the
primary subscription. Matched queries now succeed and indications arrive:
voice_enabled1, registration_enabled1, registration0, technologyWWAN1,
no protocol failures. Native iOS still reports IMS voice/SMS unregistered,
VoLTE preference enabled but support/availability false. This is progress
in actual IMS integration, not a working VoLTE call or speech path claim.
The working WAN retains dual families, actualTX8899/RX145656/drop0.
293 reuses the exact292 kernel/ADT; only matching userland is updated.

Host/deployment and actual post-fix outcomes are recorded after execution.
No system backup, Data reset, benchmark, synthetic signal/phone/network,
PR/push or automatic reboot timer.

Apply the same explicitly requested visual capabilities to the original
Music, MobileTimer, ClockAngel and Phone processes through the existing
bounded adapter-selection rule. The host/controller and activity clients
must agree on native availability. This adds no fabricated activity and
does not change the apps' entitlement or voice enrollment. Static init
was rebuilt with image verification disabled per the user; original
remote workflow/build scripts remain untouched. The second on-demand
write stages only this init file before the first293 boot, preserving
all guest filesystem state and the prior committed runtime update.

The native TUCallCapabilities VoLTE capabilities come from the original
callservicesd telephony service. Extend the same actual HasBaseband/
cellular/SIM capability adaptation to that process; its CTGestaltHelper
must not retain the earlier false hardware answer while the UI is fixed.
This adds only the existing hardware adapter, not UIKit/SpringBoard hooks,
to callservicesd. All IMS registration, carrier, voice and error results
remain native. Do not synthesize supported/registered/available flags.
Final init and USB adapter compiled successfully and are staged as a
separate tracked edit over the prior committed guest checkpoint. No full
system capture, backup or stale metadata overlay is used.

## Actual293 deployment and current result

Three sequential tracked native edits committed765952,421888 and557056
changed OS bytes, respectively. They preserved the current guest checkpoint,
Data128 and SystemOS and did not back up the system. The final receipt is
services293/os-telephony-update/installation.json. Temporary boot of the
exact292 kernel/ADT completed successfully; no reboot was requested after
observation. USB remains available.

The native Dynamic Island controller is now actually present1 with active
scene1. Its original default frame is117.3,14.0/125.3x36.7 in the actual
360x804 embedded scene. The native embedded delegate also returns that
real controller. This crosses the earlier nil-constructor blocker. Activity
rendering and user interaction still require visual/user confirmation;
no screenshot or fake always-on island was used as evidence.

Native slot-one status remains registered2, cellular-registered2,
providing-data1 and data-type11. Native bars remain0/max4, not fabricated.
Physical WAN advanced through23409completedTX/97797RX/drop0 in the first
capture; no captured modem fatal. Actual IMS primary binds1/1, voice and
registration settings1, registration0. VoLTE calls/audio are not qualified.

Three initial captures plus the bounded follow-up completed. They did not
capture another backboardd/SpringBoard crash, but they also did not capture
a post-fix physical brightness or volume-key action. Do not describe that
absence as successful reproduction/validation. A combined UI question is
pending for brightness, physical volume HUD/audio and active timer/music
Dynamic Island. Keep the phone running for that observation. No PR/push.
