# Native IMS setting admission436

The independent IMS component now has a separate actual configuration query.
It reads the reviewed IMS settings90 endpoint with authoritative UIM observation
before and after the reply. This query does not bundle registration and service
queries into its result: a physical configuration read can preserve its own
outcome when those separate queries fail. Actual bound session/card prerequisites
remain required. Up to16 callers share one configuration read. Missing optional
fields stay unknown, and concurrent full refresh or setting work returns a real
busy result instead of overwriting a newer observation.

Configuration mutation now requires live authorization and a single admission
ticket allocated/submitted under the same lock as stop. Stop revokes it before
queued work drains. The guard runs before prerequisites and again immediately
before actual IOABP write, with configuration/card freshness and the current
owned IMS client receipt. The voice setting is explicit; the registration TLV
is omitted unless separately requested. A VoLTE-only intent must not implicitly
enable global IMS registration. No automatic enable, retry or reset runs.

After a real Set8f ACK, a newly submitted configuration90 query supplies observed
physical fields. Completion checks the requested fields against this reply.
Requested booleans are never copied into the physical snapshot. An ACK is
acceptance; timeout, missing fields or mismatching readback cannot become an
enabled-state success. Card/session change and failed reads preserve actual
errors and revoke pending work.

Command admission now also covers the shared UIM client's actual receive order.
The UIM producer records its owned client allocation/generation and actual
CardStatus frame receipt. IMS setting and VOICE mutations carry that observation
through the broker. The channel checks up to4 dependency receipts against its
actual owned-client map on the same queue as receive and write. A newer UIM frame
already processed by the channel rejects the write even if its card event has
not reached the business queue yet. Released/recycled/foreign client evidence
also rejects the write. This closes a cross-client queue gap without claiming
knowledge of unreported radio state. These internal tokens are not subscriber
identities or credentials supplied by native IPC callers, and are not logged.

Native capability investigation also clarified the remaining interface. Original
getCallCapabilities returns a six-field CTCallCapabilities secure model, including
separate Wi-Fi emergency/carrier policy. Original getCapability/canSetCapability
reply with BOOL, NSDictionary and NSError. TUCallCapabilities reads its original
callservicesd sender-identity state; the existing hook bypasses that state. A
complete replacement therefore needs actual native capability authorization,
carrier inputs and sender-identity integration. This stage does not fabricate
the missing booleans or expose an unqualified setting selector.

The current evidence does not establish an IMS-settings supported-message bitmap
query. No guessed message identifier or unconditional canSet=true is added.
The guarded setting/query source remains available for the forthcoming authorized
native handler; native capability frontend integration is still unfinished.
No process hook is retired by this stage. Five injection rules and eleven
patch-site source files remain, together with the rest of the migration scope.

As requested, no compilation, linking, signing, tests or device operations ran.
Only selected native ABI/source inspection, metadata parsing and whitespace
inspection ran. All798 deleted uninstalled products remain absent; no current
migration candidate exists. No main/job/port ownership handoff is selected.
Complete all source migration and obsolete-path audit before building, and keep
installation/boot held until later explicit user authorization.
