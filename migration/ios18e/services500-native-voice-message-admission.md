# Native VOICE message admission500

This round continues only libpong-ims18.dylib. It connects actual VOICE
GetSupportedMessages evidence to the finite DTMF backend, retains its actual
owned-client/card identity, and rereads calls before the real mutation boundary.
It does not infer hardware support from a protocol declaration, expose a new
native UI capability or retire the remaining IMS server. Source is uncompiled,
unlinked and unactivated; no support query or DTMF command was executed.

First-party libqmi schema specifies VOICE1e with successful Result TLV2 and List
TLV10, a little-endian16-bit length followed by bitmap bytes. The project's own
supported-message formatter establishes messageID=8*byteIndex+bitIndex. The own
codec uses these facts without copying implementation. It requires actual
service9, non-indication1e, nonzero actual CID/transaction/channel/receipt, fresh
source time, unique bounded TLVs, exact successful four-byte result and complete
list extent. The65536 possible message IDs cap the bitmap at8192 bytes. An actual
empty bitmap is known no advertisement; missing/malformed/error data is unknown
and cannot produce a positive or negative capability fact.

DTMF now first reads the selected authoritative card and sends an actual1e query
on its already allocated/bound VOICE client. The reply must match that client's
actual CID/channel. It retains the real allocation token, current card generation
and oldest support-response receipt. If28 is not advertised, the operation ends
with ENOTSUP before any DTMF write. A QMI query failure preserves its own error;
it does not pretend a Burst request was sent and rejected. There is no fabricated
support bitmap, unsupported-query fallback, cache timestamp renewal or automatic
retry.

The support reply itself advances the actual VOICE client's receive counter.
Reusing the previous call-list receipt would therefore defeat or bypass the
existing command fence. The backend now requests a NEW call-list command after
support, using afterCurrentQuery=true if another read is already in flight. It
keeps the original exact call-list receipt fence. At final issue, that call list
must be newer than support; the actual support allocation and card generation
must still match; its bit and age are rechecked; and the exact active target
plan is rebuilt after current UIM work. The driver-queue guard independently
requires the support's original timestamp to remain within15 seconds. It never
renews that timestamp using a later call refresh.

Each asynchronous card/support/post-support-call callback captures and checks
the same mutation admission ticket before changing operation state. A late
callback from an already completed attempt cannot install a plan into another
admitted operation. The actual command reply, post-ACK call read and issue-card
reply now use the same rule; a mismatched old ticket returns without completing
a newer mutation. Admission counters reject exhaustion and stop invalidation
never wraps. New support metadata is cleared on finish/new admission and existing
stop paths. The actual final VOICE receipt fence, independent UIM client
receipt dependency, live caller authorization and mutation ticket still run at
the native IOABP write boundary. Message28 specifically requires the support
gate, so a missing private plan cannot silently disable the check.

This remains the existing one-mutation backend with bounded transport requests
and call/UIM waiters. Each real QMI request keeps its existing5-second timeout;
this multi-step operation is not claimed as a total5-second deadline. Logical
controller completion and physical native request completion remain separate.
Allocation/Objective-C failures preserve errors and release the logical attempt;
unknown effects are never automatically replayed. ACK still means modem
acceptance only, not tone/audio/remote delivery.

GetSupportedMessages answers which command IDs that actual client advertises.
It does not answer call types, native CTCallCapabilities, IMS registration,
VoLTE CanSet, provisioning, emergency APN or tone-duration policy. No new field
is supplied to those native models or notification interfaces. Continuous
Start29/Stop2a, native front-end envelopes, ownership/drain, media and their policy
still require their genuine implementation. An advertised continuous command
would not by itself complete those paths. No continuous intent is converted to
the finite burst backend.

The existing user-authorized administrator window was confirmed live and brought
to the foreground. No duplicate prompt, password access/input or new mount was
attempted. Original read-only ABI mounts still need that authorization; current
source work continues without claiming target binary/runtime qualification. This
round does not replace missing native front-end evidence with guessed fields.

Focused/full audits derive1e/List/count and bitmap indexing from primary sources,
check all actual callback tickets and allocation/card/receipt/age joins, verify
the mandatory new call read and unchanged driver fences, and inspect all old
IMS build/bootstrap/packaging/runtime references. Current inventory is30 own
components,688 manifest paths, three old rules and five patch-bearing files.
IMS still has one server patch file,13 static attach expressions, seven callback
rows and zero client replacement targets. No old rule retires. All798 deleted
uninstalled products remain absent.

Only source/API/ABI, AST/JSON/TOML, lexical/reference/whitespace inspection ran.
No tests, MIG generation, compiler/linker/signing, original target/API or QMI
command, image/hash verification, phone interaction, install or boot ran. Complete
all migration and obsolete-path audit before building; installation/boot still
need later explicit authorization. Full native carrier/emergency/call/media/SMS/
data and coherent independent service ownership remain incomplete.

Protocol and indexing facts were read from the libqmi project's own
qmi-service-voice.json and qmicli-helpers.c. Source/ABI dumps remain private;
only own bounded protocol code and migration records enter the public manifest.
