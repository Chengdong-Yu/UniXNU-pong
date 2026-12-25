# Native WMS storage source514

This round continues only libpong-ims18.dylib. It adds a genuine WMS storage
source to the independent cellular service, using its owned shared QMUX broker.
It does not complete SMS or retire the old IMS server injection. Source is
uncompiled, unlinked and unactivated. No native SMS endpoint or job is selected.

The component allocates an actual WMS service5 client, reads its actual supported
message bitmap1e and requires BindSubscription4c. The exact22G100 native sender
and serializer establish TLV1 with a one-byte binding. The public constructor
mapping now requires its own reviewed WMS0/1 value; it never converts an IMS,
NAS, VOICE, WDS, native or physical slot into that binding. Startup confirms
actual same-application UIM before binding and again after its real ACK.
Startup does not read the SMS store or PDU bytes. Success is client startup,
not native SMS integration, message delivery or media/network readiness.

Explicit private list/read APIs require a supplied live caller authorization.
The controller adds its current admission ticket and forwarding lifetime, and
checks that guard again before handing private bytes to the consumer. No
native SMS grant category is guessed or accepted from a caller-supplied value.
The future original native SMS frontend must supply its reviewed real grant.

Each read confirms authoritative UIM, re-reads supported messages, then sends
ListMessages31 or RawRead22 with the actual storage and GSM/WCDMA mode1 fields.
UIM allocation/generation/CardStatus receipt is a dependency at actual IOABP
write. The write also requires the unchanged operation epoch, an uncompleted
operation, unrevoked guard and absolute15-second deadline. Matched service,
client, message, transaction, actual frame sequence/receipt, result TLV and
complete bounded TLV extents are checked. Errors from the actual broker/modem
remain errors. Duplicate TLVs and malformed successful replies are rejected.

List results have an exact u32 count and five-byte rows, bounded at256 entries,
with unique indices and actual tags0..3. Raw results require tag/format/u16 length
and exact nonempty extent, bounded at4096 bytes. Only actual format6 point-to-
point3GPP bytes are returned. Unsupported formats are errors, never decoded
into invented native message objects. No private bytes are logged or persisted.
No explicit tag modification, Delete, Send, ACK, SetRoutes or transfer-event
subscription is issued. This does not assert that firmware RawRead itself has
no tag side effect. A new post-read UIM query confirms the exact application,
card/channel and oldest actual source age; an intervening WMS indication
invalidates the store observation. Errors clear any partially obtained payload.

There are16 retained operations per instance and32 process-wide, admitted
before queue submission. Logical timeout does not release a lease still held
by an actual unresolved callback. Stop waiters and timer-expired collections
have fixed bounds. Public Start/Stop admission and queue submission share a
mutex. Stop is terminal for each instance, including Stop before Start, and no
queued or later Start can clear it. Stop withdraws actual write guards immediately.
Timed-out/completed work cannot write after an explicit new-instance reopen.

The ownership audit found and corrected an initial allocation race: Stop used
to see no client while AllocateCID was still in flight. It now waits for that
actual callback, records ownership before testing logical cancellation, and
only reports release success after the real CTL ReleaseCID callback. An
allocation error cannot prove no remote ownership, so it is retained as an
error/quarantine instead of authorizing shared close. Failed/uncertain release
keeps the actual client and broker/UIM owners; there is no automatic retry or
fabricated release. Shutdown exceptions fail admitted waiters and preserve
uncertain ownership. Even callback quota exhaustion still enqueues cleanup.

Controller startup now waits for six actual DMS/WDS-profile/WMS/VOICE/NAS/IMS
results after UIM admission. Explicit reopen revokes WMS immediately, waits
for actual VOICE cleanup and actual WMS release, and only then stops shared
UIM and closes/reopens QMUX. The replacement WMS instance is constructed only
inside the successful actual close callback, before new session startup.
Stop/destruction likewise retain the dependencies
through both results; either error prevents claiming shared-close permission.
No new main, native Mach port or exclusive ownership handoff is selected.

Carrier investigation did not complete the GSMA parent policy. Existing485
evidence already proves the native CarrierID/1xIMSI branches; an absent field
in our partial source cannot prove absence in the actual activation context.
No repeated guessed parent predicate, MobileActivation shortcut or legacy BSP
activation flags were substituted. Complete carrier/global/default/country/
activation, emergency/configured-data/native capability and SMS/send/receive/
ACK/route/native frontend/call/media/ownership work remains required.

Focused item and recursive source audits cover the new source, original WMS
protocol facts, actual binding serializer, controller admission/shutdown,
future builder, manifest and all existing source/build/bootstrap/package/runtime
selections. Inventory is31 components,74 recursive code files,704 manifest paths
with no missing files, three old injection rules and five patch-site files.
The IMS item still has one server patch source,13 static attach expressions,
seven callback rows and zero original client replacement targets. None of its
five complete retirement conditions is fulfilled; no old rule retires.

Protocol schema facts come from the primary libqmi WMS schema and enums;
implementation is our own bounded parser, with no copied library implementation.
Bind4c comes from the selected original native ABI, not an unrelated service.
Raw Apple ABI dumps remain private. Only source/ABI, AST/JSON/TOML, lexical,
reference and whitespace inspection ran. These are not C++ semantic, runtime,
native-client, firmware or hardware validation. No tests, MIG, compiler, linker,
signing, native iOS function, modem/native request, phone operation, installation
or boot ran. Full migration/retirement/audit must precede building. Installation
and boot remain held until later explicit authorization. There is no current
installable candidate; all798 previously deleted products remain absent.
