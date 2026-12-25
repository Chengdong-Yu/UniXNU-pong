# Native WDS profile source491

This round continues the remaining libpong-ims18 server item. NativeWdsProfiles
adds an owned WDS profile reader over the existing genuine IOABP/QMUX broker.
It supplies actual modem configuration evidence for the data/emergency work,
rather than extending an error-only native endpoint or guessing policy flags.
The controller owns this source and an explicit WDS subscription mapping.

Startup allocates a real WDS client, sends Bind Subscription AF and requires
its actual result, then reads Get Bind Subscription B0 and compares the actual
returned subscription. The explicit WDS1/2/3 namespace is independent of NAS,
VOICE, IMS binding and native/physical slots. Default0/Any are not substituted.
A new UIM status observation admits the actual ready selected application and
transport/card generation; local client binding proves neither profile presence
nor bearer/native-context readiness. Startup reports binding only. An early
source draft used B3 for the readback; cross-check against the primary schema
corrected every call/parser to B0 before build, target or device execution.

An explicit read gets new CardStatus evidence, rechecks actual WDS binding,
reads the complete3GPP profile list2A, and reads every listed profile2B twice.
Complete transient settings TLV bodies must match between passes, including
fields which the output does not interpret. The full counted list is read
again and must have identical type/index/name entries, followed by binding
readback. A newly submitted final CardStatus command must preserve the exact
application/card/channel and have a later actual UIM client receipt than the
initial status. The result retains the oldest actual card/wire receipt.
Equality is a before/after observation, not a claim that another modem actor
cannot change a profile immediately after it was observed.

The reader rejects duplicate or malformed TLVs, inconsistent operation results,
wrong client/channel/message, duplicate or dangling profile indices, truncated
counted records and over-limit input. Actual empty lists remain known empty;
unknown/failing reads stay absent. Ordinary QMI errors retain their domain and
actual codes, including the observed extended profile error field. Output
preserves raw counted names/APN bytes, optional PDP type, optional disabled
flag and actual64-bit APN type mask. Missing optional fields stay missing;
unknown enum/mask bits are preserved. Credentials and other complete settings
bodies stay transient for equality and are never snapshots, wire output,
logs or persistent files.

The actual WDS emergency tag is mask bit9. This is not original native purpose
0x40000, a filtered carrier CB_APN selection, an owned configured native data
context, bearer activation or emergency calling permission. No profile is
created, modified, deleted or selected as a network session. No Start/Stop
Network request, modem reset or SIM mutation is issued. The existing native
six-field query/notification still has missing full carrier/APN/configured-data
sources, and this raw source is deliberately not cast into those booleans.

Limits are64 profiles,16 admitted callbacks before queue submission,1KiB per
retained name/APN value,256KiB retained output and4MiB transient first-pass
settings. The shared native transport frame bound also applies. One coalesced
read uses a45-second absolute deadline and5-second individual modem requests.
Per-operation atomic authority and deadline are checked at actual driver write;
late replies cannot mutate a newer read. Same-card observer failure, channel
failure, stop, read error or expiry withdraws evidence. No source receipt is
renewed by a second equal settings read, cached snapshot or callback hop.

Stop revokes source admission immediately and releases the actual client
through the existing broker. Late successful allocations are released even
after cancellation. Transferred card/message snapshots use retained bounded
objects and allocation failures preserve single completion. Actual request
callbacks/leases remain retained until the transport returns, while subsequent
admission is bounded. Epoch/receipt identifiers are not reused on exhaustion.
A one-second source timer enforces setup/read deadlines and45-second expiry;
there are no retry, reset or reconnect loops.

The controller requires an explicit wdsSubscription, starts WDS after actual
UIM admission alongside its other real consumers, includes that startup result,
and stops it on reopen, stop and destruction. Its internal readDataProfiles
method reaches the actual source. No main, job, native method/secure-wire class,
port takeover or bootstrap selects this independent source yet. The UIM
refreshAfterCurrent wrapper reuses the existing bounded next-query path so
post-read confirmation cannot borrow an older in-flight CardStatus command.

UniXNU's QcomBaseband catalog, README and actual data-port bridge were reviewed
first. The shared upstream boundary already provides genuine QMUX/QRTR/IOKit
and data-port interfaces. Its Coachz-specific IPA and software Apple-BSP
activation acceptance are not hardware or carrier evidence for Pong and are
not copied. This source reuses the existing genuine board transport and the
user-authorized independent-service boundary. Protocol facts were checked
against the primary libqmi WDS schema and subscription/APN enums; no library
implementation was copied or native target function executed.

Focused and full audits cover exact primary message/TLV layouts, actual source
read sequences, explicit mapping, two-pass/list/binding/card confirmation,
bounds, before-queue and actual-write admission, failure/stop/expiry and all
controller lifecycle calls. There are27 own components,669 manifest paths,
three old injection rules and five patch-site files. No old rule retires; full
native carrier/APN/context/data/call/media and ownership work still remains.
All798 deleted uninstalled products remain absent and there is no candidate.
Current source is uncompiled/unlinked and the independent service unactivated.
Only source/ABI/primary-schema, AST/JSON/TOML, manifest/reference and whitespace
inspection runs. No tests, compiler/linker/signing, target/signature/hash
execution, phone operation, installation or boot runs. Complete all migration
and obsolete-path audit before building; installation/boot still need later
explicit authorization.
