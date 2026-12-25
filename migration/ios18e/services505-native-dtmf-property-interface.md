# Native DTMF property interface505

Current source follow-up: [508 per-call Type](services508-native-call-scoped-dtmf-type.md)
reconnects Type only to proof-qualified own call-model lifetimes. The incorrect
global producer stays deleted; Start/Stop/SendNow remain ENOTSUP. Status below
records this earlier source stage, not complete current DTMF behavior.

Current source correction: [506 call-scope audit](services506-native-dtmf-call-scope-audit.md)
removed the controller-global Type producer described below. Original Type is
scoped to a selected call model. All property intents currently return ENOTSUP
while genuine target/queue policy remains incomplete;505 was never built or deployed.

This round continues only libpong-ims18.dylib. The restored selected22G100 shared
cache establishes the actual original DTMF property wire. Own source now parses
that contract with its live native phone authorization and implements the
configured type property's explicit read/write path. It does not activate a
service, patch a native client or claim that tone-control frontend behavior is
complete. Source is uncompiled, unlinked and unactivated.

Original CoreTelephony CTDTMFPlayStart forwards its input unchanged to
_CTServerConnectionStartDTMFTone. That function creates kRequest=
kCallSetDtmfToneProperty plus signed32 kCallDtmfStart serialized as XPC_INT64.
Stop and SendDigitsNow use the same request with kCallDtmfStop or
kCallDtmfSendNow containing XPC_NULL. They contain no UUID, source or digit buffer.
The exact libxpc import targets were resolved from the selected cache: the helper
really calls xpc_null_create, the scalar calls xpc_int64_create and the transport
uses xpc_connection_send_message. A zero passed to the null-value helper is not
a Boolean false value. A single local submission return is not a modem result.

Original SetDTMFType uses that setter request with kCallDtmfType as the raw
unsigned32 setting serialized as XPC_INT64. GetDTMFType uses
kCallGetDtmfToneProperty/kCallDtmfType=XPC_NULL, performs request/reply IPC and
reads the matching named integer from the reply. The original server stores
the raw32-bit pattern in its DTMF handler and sign-extends it into the reply;
that readback conversion is preserved by the own configured-property producer. The actual original dispatch
table assigns category6 to both commands. Own request admission therefore uses
the existing live audit-backed phone6/SPI3/actual legacy boolean grant checks,
not public-list authority, a caller-supplied category or PID/UID bypass.

The own bounded parser requires exactly the command and ONE original property.
It distinguishes signed32 Start from unsigned32 Type and native NULL Stop/
SendNow/Get, rejects Boolean/string/unsigned-XPC substitutions and extra fields,
and admits no UUID/source/other-call field. It keeps raw values and intent; it
does not reinterpret them as an ASCII digit, tone duration, target call, QMI
command or actual voice capability. Setter is added to the original allowed
one-way operations; getter still requires its actual reply path.

The controller implements configured Type only: an authorized explicit setter
records exactly that32-bit configured value on the existing serialized handler
queue, and the getter returns it under the original kCallDtmfType key. Output
allocation occurs before committing the value. The property survives a modem
reopen in the same controller, while a new controller starts unknown and reports
ENODATA until a genuine explicit setting is received. There is no invented
startup default, readback from another owner, persistence, modem success,
CanSet/CTCallCapabilities claim or tone delivery assertion. Actual final peer
admission is still rechecked by the existing native server reply path.

Original backend evidence explains why Start cannot yet be routed merely from
the raw property. Eureka startDTMFTone can choose Burst28 for type0 only when its
actual kSendDTMFInBursts device/carrier predicate permits it; otherwise it chooses
Continuous29. Stop similarly omits a continuous stop in the qualified burst
case. Native short/long policy is not the independent backend's explicit finite
Burst intent. SendNow has no digits and depends on the original DTMF handler's
queued digits/pause policy; it must not be turned into a made-up buffer or a
successful empty send. The separate structured SendDTMFRequest has uuid/digits/
softPause/hardPause fields; it is a different original internal contract, not
permission to attach those fields to the legacy property message.

Start/Stop/SendNow are parsed as their actual original intents and pass through
native operation authorization, but the controller returns ENOTSUP while target,
policy and queue producers remain unqualified. They do not invoke existing own
Start/Burst/Stop APIs or acknowledge false tone success. Complete genuine routing
still requires the original no-UUID target-selection and pause/type policy plus
current call/subscription evidence and owned cancellation. This is a precise
partial frontend, not completed native DTMF integration or adapter retirement.

An original OS read-only mount request was started only after the previous
administrator processes had been confirmed terminal. It uses the user's earlier
explicit authorization for a secure local administrator dialog. Its actual
osascript handle49168 completed with exit0 without restarting it; no credentials
were read, entered or captured. Both actual volume and media are read-only with
permissions enabled on the selected22G100 D94 OS. The newly available original
CommCenter property handlers were inspected through their queued model delegates
to the actual DTMF raw32-bit field store/load, confirming the configuration and
sign-extended readback. Complete tone policy/queue/target routing remains pending. No image verification or target binary execution ran.

Focused/full audit covers exact client payload and native NULL/signedness/import
facts, actual phone dispatch category, strict request shape, one-way setter versus
reply getter, configured-value provenance/error behavior, unsupported mutation
policy, old native method replacement sources and all build/bootstrap/package/
runtime references. Current inventory is30 components,693 manifest paths, three
old rules and five patch files. IMS still has one server patch file,13 static
attach expressions, seven callback rows and zero client replacement targets.
No old rule retires. All798 deleted uninstalled products remain absent.

Only bounded source/API/ABI, AST/JSON/TOML, lexical/reference/whitespace inspection
ran. No tests, MIG generation, compiler/linker/signing, original target function,
modem/native request, phone operation, image/hash verification, install or boot
ran. Exact runtime, complete DTMF frontend/duration/pause/recovery, carrier/
emergency/call/media/SMS/data and coherent independent jobs/credentials/native
ports/exclusive QMUX handoff remain incomplete. Full migration and obsolete-path
audit must precede build; install/boot still need later explicit authorization.

Raw original ABI disassembly remains private. Public source contains own bounded
request handling and original protocol facts, not Apple implementation or fixed
image-offset calls.
