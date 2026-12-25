# Native owned burst DTMF499

This round continues only libpong-ims18.dylib. It adds actual finite Burst DTMF
encoding/submission and an explicit controller consumer using the observed call
UUID. This moves missing call behavior into the permitted independent service
through its genuine QMUX boundary. It does not patch CommCenter, replace native
methods, select a new native port or retire the remaining IMS adapter. Source is
uncompiled, unlinked and unactivated; no modem command has been executed.

First-party libqmi VOICE schema defines Burst DTMF28: Data TLV1 contains actual
CallID, one-byte digit count and digit bytes; successful response CallID is TLV10.
The own codec implements those protocol facts without copying an implementation.
Digits are explicit finite burst intent, limited to32 bytes by the own service,
with0..9,star,hash,A..D accepted. Invalid/empty/oversized input is an error, never
truncated, dialed or reinterpreted as a different operation. This is an own service bound, not a universal native UI or modem protocol maximum.
The schema is not a device support probe; actual unsupported modem responses
remain errors.

Request planning requires a fresh actual known VOICE list/receipt and the exact
numeric ID plus nonzero observed lifetime. Only an actual active ordinary
supported-family call with known direction is admitted. Held, waiting, ended,
emergency, unsupported-family and conference targets cannot silently become this
operation. Duplicate IDs, stale life/session/card/source and missing facts remain
errors. The planned target includes actual state/type/mode/direction/ALS/lifetime,
and is rebuilt and compared after current UIM work before posting the command.

NativeVoiceSession reuses its existing single admitted mutation, current own
VOICE allocation, selected UIM before/after checks, live caller intent grant,
actual15-second VOICE/45-second card source ages and actual receipt dependencies.
The existing channel-queue VOICE receipt fence and separate actual UIM client
receipt dependency are checked before real IOABP write. A newer call/card frame
prevents use of queued old assumptions. A target cannot be replaced merely by
reusing its numeric modem ID. Private digits are retained only for this bounded
operation and are never printed or persisted.

An actual matched negative QMI28 response preserves generic QMI rejection data;
no Dial-specific reason conversion or native control-failure event is invented.
A positive response must include the actual matching CallID. Accepted=true means
only the actual modem accepted the command. Existing post-command real call-list
refresh remains separate state evidence; no tone-played, digits-delivered, audio
or remote interaction result is fabricated. Transport failure/timeout is unknown
acceptance and is never automatically retried. Reconciliation does not establish
whether those digits were received by the other party.

The controller exposes only an own internal sendBurstDtmfForCall operation. The
future real native frontend must supply its live phone/user-intent admission.
The controller admits16 process-wide logical consumer leases before work and
completes each request only once through its VOICE/UIM/command callback chain.
Cancellation can complete that logical request before underlying transport work
returns; the shared broker/channel retains its existing actual pending request
and buffer ownership. Logical completion is not physical cancellation proof. It refreshes
actual VOICE, samples authoritative UIM, updates/resolves its actual call UUID
directory and invokes the shared backend with the same nonwrapping controller
ticket/live guard. Stop/reopen/destruction revoke authority through existing
lifecycle checks. Async allocation/Objective-C failures preserve cancellation,
release admission and leave ambiguous operation state requiring reconciliation.

This internal interface is not a guessed legacy/native DTMF request. Existing
private evidence identifies original native DTMF symbol names and the separate
legacy tone-property requests, but does not establish every original frontend
field/reply/duration policy. Native UI routing, continuous Start29/Stop2a,
conference/emergency/CDMA policy and actual tone/audio effects remain unfinished.
No continuous-tone intent is downgraded to burst. Original clients still use their
current routing until complete coherent service ownership exists.

Existing carrier work also remains incomplete: actual CarrierID/activation and
parent routing must be supplied before final GSMA/global/default/country policy.
Missing own CarrierID is not proof of native absence. The498 data/DNS observations
remain distinct from native configured emergency contexts and six-field call
capability. This DTMF stage does not narrow the full migration objective or make
those unfinished inputs disappear.

Focused/full source audit covers exact first-party TLV/message/response shape,
private finite input bounds, current target plan/recheck, actual transport/UIM
fences, error/timeout/ACK semantics, actual controller consumer and all remaining
old IMS build/bootstrap/packaging/runtime references. Expected current inventory
is30 components,687 manifest paths, three old injection rules and five patch
files. IMS still has one server patch file,13 static attach expressions, seven
callback rows and zero client replacement targets. No old rule retires. All798
previously deleted uninstalled build products remain absent.

Only source/API/ABI, AST/JSON/TOML, lexical/reference/whitespace inspection ran.
No tests, MIG generation, compiler/linker/signing, original target/native command,
image/hash verification, phone interaction, install or boot ran. Finish all
migration and obsolete-path audit before building; installation/boot still need
later explicit authorization. Full call/carrier/emergency/media/SMS/data and
coherent independent native service ownership remain the requested scope.

Protocol facts were read from the libqmi project's own data/qmi-service-voice.json
and qmi-enums-voice.h. Original selected22G100 symbol/dispatch evidence remains
private in local prior ABI records. No original binary/ABI dump or third-party
implementation is published with this source.
