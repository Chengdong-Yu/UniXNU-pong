# Native status-bar capabilities, system aperture and IMS

## User-confirmed baseline

The user confirms services290 shows the native Control Center cellular
button and the real phone number in Cellular Settings. Only the status
bar's cellular state remains absent. Preserve these fixes and actual
cellular HTTP200/WAN operation. Leave the final phone running without
reboot timers; no full-system capture/backup, Data reset, PR or push.

## Concrete status-bar omission

Original22G100 SpringBoard UUIDe6fdffb9b61438e1a5112714161b5cb9:
SBTelephonyManager initWithStateProvider:wifiDomain:bluetoothController:
(relative0x1b5a40) reads contains-cellular-radio, CellularTelephonyCapability
and cellular-data, then caches three hardware booleans. The original
SystemStatusServer UUID8664d15448f6325795c8b76e4957a592 also initializes
STTelephonyStateProvider from contains-cellular-radio. That spelling was
not canonicalized, while the Control Center spelling cellular-data was.
SpringBoard additionally reads data-plan to set up its data path.
Canonicalize precisely those original hardware names to existing actual
Cape/X65 capabilities. Never supply fake signal, registration or RAT.
A bounded native snapshot reads SBTelephonyManager and slot-one cached
STTelephonySubscriptionInfo for actual status-bar state.

## Actual IMS/VoLTE integration

Use the public libqmi IMS/IMSA schemas: service18 IMS settings GetServices
Enabled0x90; service33 IMSA RegisterIndications0x22, GetRegistration0x20,
GetServices0x21 and actual0x23/0x24 indications. Keep separate owned QRTR
ports0x150/0x151, matched endpoints/transactions/results, bounded retries,
and original native QMUX forwarding. Publish only real physical IMS
registration, service availability, technology and enabled fields on the
actual AppleBaseband provider. Remove stale fields when endpoints vanish.
Do not claim full registration from limited-registration3 or voice support
from mere service publication. No SIP credentials, identities or message
payloads are logged. No forced modem NV configuration, SIP/RTP/audio
success or synthetic call is introduced.

An explicit root-owned policy requests the original22G100 TelephonyUtilities
TUCallCapabilities VoLTE preference once. Only call the native setter when
the native capability says supported; preserve registration/carrier errors
and future user choices. Read back actual enabled/available state. This
preference does not qualify an actual IMS call or bidirectional voice audio.

## Dynamic Island

Keep the requested native MobileGestalt visual capability. Inspect actual
SpringBoard systemApertureControllerForMainDisplay, active scene and its
native default island frame. The original controller/element registration,
animations, touch and live activities remain responsible for rendering;
no fake activity or forced always-on overlay. If native geometry or scene
creation is missing, record that concrete failure for the next fix.

Host compilation, matching PAC closure/deployment and actual outcomes are
recorded below. Application and hardware success remain distinct.

## Host result

Final native arm64e source kernel compiled successfully. Fresh PAC map and
closure contain27 components and0 unresolved targets. UI/USB adapters and
native reporter compiled/signed successfully. Actual template selected
services291 kernel/ADT with panic_rec=0/capture_seconds=0; no reboot timer.
The exact native TelephonyUtilities setter/query method ABIs and image UUID
were read from22G100 before use. Query-only modem IMS code preserves
limited-registration3 distinctly from fully registered2. Installation and
actual device status/IMS/aperture observations follow.

## Actual291 observation

Actual native data status now succeeds: attached1, data-possible1,
indicator8, RAT10, bearer6, one active context. SpringBoard hardware
radio/telephony/data all1 and its real slot-one status reports registered2,
cellular-registered2, data-type11, providing-data1, bars0/max4. Physical
WAN stays ready with completedTX400/RX4275/drop0 in the first capture.
There is no invented signal or5G label; visual status still needs feedback.

Native Dynamic Island main-display lookup returned no controller or active
scene. The original embedded-display delegate does create a native
SBSystemApertureController, while the application's main-display getter
filters connected display identities.292 retains the original getter
first and permits only the actual embedded scene's existing controller
as fallback under the explicit visual-feature policy. It creates no fake
activity/controller and never selects a remote display. Record actual
scene/delegate/controller state after boot before claiming a visible island.

The actual modem exposes IMS settings and IMSA services. Indication
registration acknowledged but status/settings queries failed. Complete
required independent primary-subscription binding first (IMS0x98/TLV1;
IMSA0x33/TLV10; subscription0). Require real ACK before each endpoint's
queries. Keep native errors per request and concise bounded status lines
so error values are not truncated. No NV/service-enable success is faked.
Native VoLTE preference reads enabled1, support0 and available0; actual
CoreTelephony IMS voice/SMS registration remains false. Calling is not
qualified from a preference bit.292 follows these concrete missing links.
