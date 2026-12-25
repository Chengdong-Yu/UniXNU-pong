# Native calling Wi-Fi path source482

This round continues the libpong-ims18 injection item. An independent native
Wi-Fi path observer now supplies the calling policy's actual global Wi-Fi
observation to the existing controller and private listener snapshot chain.
The complete call-capability response and injection retirement remain pending.

The selected original telephony producer uses Network.framework's
NWPathEvaluator.sharedDefaultEvaluator and Foundation observation of its path.
Its wifi_status value follows path.usesInterfaceType(1). Original Network
metadata and implementation establish the same signed64 argument ABI and
the public Network Wi-Fi interface type. The own source calls these original
interfaces with exact22G100, class-image and method-ABI checks. It creates no
connection, endpoint, network probe, Wi-Fi-only evaluator or interface setting.

Provenance review corrected an in-progress mistake before building or target
execution: the adjacent default-path field is internet_status, with a separate
callback and companion branch. That branch is not part of wifi_status. The
original wifi_status callback reads the separate Wi-Fi Boolean field. The own
source now excludes the unrelated boot-strategy/companion classification.
The other native WiFiPathObserver used by DataNetworkMonitor also has distinct
path-status/CoreWiFi policy; those conditions are not added to calling policy.

UniXNU/Sheng's Wi-Fi integration supplies native link/interface events. The
calling observer consumes the selected OS's resulting default-path interface
at the native client boundary. It does not read a custom board readiness flag
or replace an OS consumer. Original method implementations and code pages
remain untouched by the new component.

NativeWifiPath construction creates only its own local state and queue. Start
obtains the actual original default evaluator, registers its own path observer,
and reads the original path. Initial and later path notifications coalesce to
one queued read per observation lifetime. A15-second timer performs a new
authoritative evaluator.path read so unchanged native state can be observed
again. The receipt is captured immediately after that API returns. A cached
snapshot read never renews it; the existing45-second freshness limit withdraws
an expired observation.

A nonnull reviewed path yields nativeStatus1 or0 from the actual interface
predicate. A missing path remains ENODATA. Framework/ABI errors and native
exceptions withdraw the source; they do not become unavailable observations.
The source does not interpret a successful callback as connectivity, IMS,
carrier authorization, emergency call or media readiness.

Admission is bounded before queue submission:16 retained explicit requests per
source and four actual native observer registrations process-wide. Refresh and
snapshot requests retain their admitted authority generation, so an old queued
request cannot complete from a later observation lifetime. Stop immediately
revokes authority and queues native observer removal. The actual native state,
observer and registration quota remain retained until removal returns. A failed
removal is quarantined with its quota retained; it cannot authorize a new
registration. Queued stop/start admission is serialized, generation counters
never wrap, and partially configured dispatch timers are balanced before
release. Native callbacks retain the own observer during their invocation.

The controller starts the global source separately from modem startup. It
forwards actual observations and source errors through a dedicated generation
floor into the existing coalesced private snapshot. A modem reopen refreshes
the same global source. Controller stop and destruction revoke it; a later
start follows the queued native cleanup. This observation is not a modem
binding or native-slot mapping, and modem startup does not turn a Wi-Fi error
into success or failure of the radio.

The listener retains the typed observation internally. No new protocol method,
secure-wire class, capability result or notification exposes this partial
state. Full carrier and filtered emergency CB APN providers, configured
emergency data context, native call-capability responses/events, TU sender
identity and coherent service/modem ownership still need completion before
the libpong-ims18 source/build/bootstrap/package/runtime paths retire. Other
injection and hardware requirements stay in the full goal.

The focused item and full source audits include source ownership, request
generations, observer-removal lifetime, private protocol boundaries and the
remaining old references. The component count is26, the manifest has661 paths,
and three old injection rules/eight patch-site files remain. No old rule is
retired here. All798 removed uninstalled products remain absent. Source is
uncompiled/unlinked and the independent service unactivated, with no current
candidate. Original ABI inputs are mounted read-only. Only source/ABI, AST,
JSON/TOML, reference/manifest/retirement and whitespace inspection runs. No
tests, native target functions, signature/hash checks, compiler/linker/signing,
phone operation, installation or boot runs. Finish all migration and obsolete
path audit before building; installation/boot remain held for later explicit
authorization.
