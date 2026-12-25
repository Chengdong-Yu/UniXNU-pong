# Native call number evidence504

This round continues libpong-ims18.dylib. Actual remote-party number observations
now retain their own presentation, source time and frame sequence through the
owned VOICE session into original native list and identification-event consumers.
No original process is changed. The old IMS server remains selected until its
complete genuine replacement and ownership handoff exist. Current source is
uncompiled, unlinked and unactivated.

The actual VOICE AllCallStatus2e remote-number TLV10 and GetAllCallInfo2f TLV11
contain optional per-call rows. A missing row does not supply a new number or an
explicit clearing value. The old own implementation recreated every list row
and lost the prior actual number whenever the next state message omitted it.
It also did not carry the number's independent age through reply queueing.

VoiceRemoteNumber now contains the actual raw presentation, allowed number
bytes, original receivedAt and receivedSequence. The decoder requires a real
owned service9/CID/channel/frame receipt, fresh source, bounded frame and complete
unique TLVs. Each optional number row must refer to an actual listed call, have
unique ID and complete bounded bytes. Allowed0 and payphone4 presentations may
retain printable bytes under the existing81-byte bound. Restricted, unavailable
and unreviewed presentation values retain an explicit empty observation and
never retain their private digit bytes. Actual allowed zero length also records
empty. Missing TLV/row retains no new observation.

NativeVoiceSession preserves an omitted row only for the SAME observed nonzero
call lifetime, same type/direction/ALS, still-fresh original source and a sequence
not newer than the current actual call list. It never copies the observation
onto a new lifetime or transfers it across stopped/reopened/card-invalidated
sessions. Any supplied empty/restricted row replaces the earlier observation.
Later call-state frames cannot renew its source timestamp or receipt. The owned
timer and explicit snapshot read withdraw expired remote observations, publish
a local publication and keep original modem receipt/time unchanged. Expiry does
not change the modem-list revision used to validate in-flight actual queries;
identity withdrawal cannot discard an unrelated real call/tone prerequisite. Stopped
sessions do not publish new identity authority from expiry.

The model independently validates retained number metadata, source order, extent,
ASCII and presentation, resets its old identity before considering actual input,
and retains only fresh observations. Encoding checks freshness again. It emits
an explicit empty kPhoneNumber for restricted, empty, missing or expired identity
to withdraw cached native identity content. This output is a privacy withdrawal,
not a claim that the network positively reported an absent caller number. It
never invents a network identity from the dialed number, SIM, address book,
country, source string or an unrelated call. Names and other identity fields
still require their genuine producers.

The exact list encoding returns its oldest consumed source receipt. It includes
a remote-number timestamp only when its nonempty value was actually encoded,
plus the existing call/end-reason source age. GetNext therefore binds only the
actual selected row, and an encoded clearing string does not inherit an expired
number's old timestamp. Encoding fails if its consumed input expired during
construction. This returned timestamp belongs to the exact body, replacing the
separate sourceReceivedAt accessor that could not describe output-dependent
identity consumption.

The controller passes that exact receipt with actual list publications and
GetAll/GetNext replies. LegacyCallInvocation validates it before queueing and the
actual legacy server validates it again after the queue hop, together with the
original live peer grant. Both checks preserve the15-second bound and reject
missing/future/stale timestamps; source time is never replaced with send time.
No timestamp or provenance field is added to the native XPC dictionary. Native
public list admission still confers no private identity grant; SPI disclosure is
checked separately twice. Ping and call mutations retain their original IPC
behavior and do not claim list freshness or identity.

Existing identification notifications compare actual per-UUID number strings,
so a genuinely new number or a restricted/empty/expiry withdrawal reaches the
original identity-change/cache-invalidation path. Retained unchanged identity
does not repeatedly change merely because later optional rows are omitted.
Events keep their existing per-event oldest source timestamps and live private
SPI/public application admission at actual send. An expired queued identity event
is rejected by those gates; no timestamp is renewed to keep it sendable. Actual
state publication gaps/errors still withdraw affected observers. This does not
claim atomic global identity continuity or reconstruct missed network history.

The existing mount authorization process ended during the round. Actual native
mount inspection confirms the selected22G100 D94 SystemOS is mounted read-only,
with permissions enabled. Its restored shared cache was used for bounded
CoreTelephony source/ABI inspection. Original list/event factories read
kPhoneNumber as a string and pass it into their own CallRef construction. Their
existing identity event/cache path is reused. OS itself remains unmounted; no
new mount request, password read/input, signature/hash verification or original
target function execution occurred. Raw ABI disassembly stays private.

Focused/full audits cover actual protocol rows and presentation constants,
independent retained age and same-lifetime binding, explicit withdrawal, exact
per-body source propagation, both actual-send query gates, existing event
consumers and all old IMS build/bootstrap/package/runtime references. Current
inventory is30 components,692 manifest paths, three old rules and five patch
files. IMS still has one server patch file,13 static attach expressions, seven
callback rows and zero client replacement targets. No old rule retires. All798
previously deleted uninstalled products remain absent.

Only source/API/ABI reads, AST/JSON/TOML, lexical/reference/whitespace inspection
ran. No tests, MIG generation, compiler/linker/signing, original target/API or
modem query/command, phone operation, install or boot ran. Native complete names,
country/ALS/extra fields, DTMF frontend/duration, unknown-command recovery, carrier/
emergency/call/media/SMS/data and independent service credentials/ports/exclusive
QMUX handoff remain incomplete. Finish all migration and obsolete-path audit
before building; install/boot still need later explicit user authorization.
