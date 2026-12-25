# Native cellular capability and subscriber presentation

Target: native iPhone17,2 / iOS18.6.2 22G100 arm64e on Pong SM8475.
Reuse the actual services286 kernel/ADT and qualified IPA/QMAP data path.
Services287 has an actual cellular-only HTTP200 response, 311 bytes,
Wi-Fi excluded. This change addresses presentation, not physical RF.

## Missing Control Center capability

The original 22G100 ConnectivityModule UUID
420f3a9758663ab7a77f84ea54a9aa05 uses
`+[CCUIConnectivityCellularDataViewController isSupported]` at relative
0x5b60. It queries MobileGestalt `cellular-data`. The existing board
adapter answered only generated capability names, and its direct native
Gestalt entry adaptation excluded SpringBoard (the Control Center host).
Canonicalize `cellular-data` and `telephony` to the existing physical
Cape/X65 capabilities and enable the same reviewed native entry hooks
in SpringBoard. Native controls continue owning enabled/flight policy;
no control is forced on and no connectivity state is fabricated.

## Real primary-slot number

The modem's successful DMS MSISDN query publishes PongModemMSISDN, but
native subscription/number models can remain empty. Add an exact22G100
CoreTelephony UUID-qualified presentation adapter for the original
subscription phoneNumber getter and synchronous/asynchronous native
getPhoneNumber APIs. Only a slotID1 context with a missing native number
can use the current validated physical registry value. Do not cache it,
use another slot's value, log subscriber contents or invent a number.
Use native CTPhoneNumberInfo and native number formatting; editing is
not advertised because this adapter has no SIM-write implementation.
The Settings localized-number path retains native formatting and valid
original values. Card removal removes the physical property at source.

Native model diagnostics report presence, slot, attached/data-possible,
actual indicator/RAT and public signal values. They do not change those
states. Record host compilation separately from device UI results.
No full-system backup, Data reset, benchmarks or automatic reboot timers.

## Host and deployment

USB adapter, UI library and bounded native model reader all compiled
successfully with the native arm64e target. The compiler's chained-fixup
linker warning is unchanged. The ownership-enabled on-demand updater
committed 745,472 changed OS bytes after 218 MiB of functional reads.
No full-system backup and no Data/SystemOS changes. Temporary boot uses
the exact services286 kernel/ADT; actual UI/model qualification follows.

## First device observation and modern API correction

288 booted, native USB pairing/session/diagnostics all returned success,
and the real primary SIM was READY with actual modem MSISDN present.
WAN remained ready, both PDP families retained, no driver drops. Early
legacy getCurrentDataSubscriptionContextSync returned no context and an
error; that query cannot stand in for iOS18's modern data descriptor.
No visual success is inferred from installation or this diagnostic.

The original CTServiceDescriptor telephonyDescriptorWithInstance uses
domain1; descriptorWithSubscriptionContext converts slotID to NSNumber
instance. Extend number matching to precisely domain1/instance1, retaining
all other domains/slots. Read actual presentation state using native
getCurrentDataServiceDescriptorSync. Resolve class-owned image UUIDs
through the actual loaded-image table rather than dladdr on cache data.
Record only bounded implementation/support/presence information directly
to console; no phone number, ICCID or IMSI appears in logs. The 289 runtime
contains these refinements; no kernel, power, IPA or radio changes.

289 final UI/helper compilation succeeded. Only638,976 changed OS bytes
were committed with ownership enabled; 221 MiB were read on demand.
The previously installed288 USB capability adapter is retained. Native
readiness, UI qualification and any remaining limitations follow below.

## Native hardware gate blocking modern queries

The actual 289 diagnostic returned CoreTelephony error19 for
getCurrentDataServiceDescriptorSync. Original22G100 source ABI inspection
shows supportsRequestWithSelector calls supportsCellular, which calls
CTGestaltHelper.hasBaseband. Its dispatch-once initializer reads the
HasBaseband MobileGestalt question. A false cached hardware answer makes
native CoreTelephony reject modern queries before contacting CommCenter.

Keep actual Cape/X65 hardware presence separate from registration and IP.
290 allows the already qualified native MG entry adaptation in the
bounded helper (still excluded from CommCenter's general overrides).
The exact22G100 CTGestaltHelper hasBaseband method in the UI consumers
uses the actual `/baseband` Cape compatible property, retaining the
original answer when that hardware is absent. It does not change radio,
SIM, signal, RAT, registration, packet completion or data policy results.
This also avoids retaining an early false hardware cache in UI clients.
Native UI integration calls its presentation initializer from the existing
native adapter lifecycle, with an idempotent constructor as fallback.
A single delayed snapshot records actual hardware gate and hook readiness.

## Actual290 result and qualification limits

753,664 changed OS bytes committed, 219 MiB on-demand filesystem reads,
no system backup and no Data/SystemOS changes. Exact286 kernel booted;
three USB captures completed and the phone remains running, without
ordinary or panic reboot timers.

Native CoreTelephony now returns an actual default service descriptor
with error0, crossing the earlier hardware-gate error19. SpringBoard's
single delayed snapshot confirms subscriber hooks active and the native
hardware gate hasBaseband=1. WAN remains ready1/error0, dual-family,
TX481/RX1474/drop0; no captured modem fatal or SpringBoard crash.

Detailed data/signal/phone queries against the helper's default service
descriptor still return native errors. These are not converted to success
and are not evidence that the visible per-subscription UI has been fixed.
Control Center supported-button creation, status-bar rendering and the
actual Settings phone-number display remain pending user confirmation;
no visual success is claimed from implementation or a host build alone.
The pending UI question was asked for288 before the290 gate refinement.
Current deployment is290. No PR or remote upload was performed.

Subsequent user feedback confirms the Control Center cellular button and
actual phone-number display work. Only status-bar cellular state is still
missing. Continue that remaining issue in services291; do not classify
these three separate presentation outcomes as equally unverified.
