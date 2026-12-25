# Native continuous DTMF ownership501

This round continues only libpong-ims18.dylib. It adds genuine continuous DTMF
start29/stop2a operations and private control ownership, and changes shutdown so
actual owned-tone cleanup and VOICE client release precede shared-channel close.
It does not add a guessed native frontend, modify another process, activate a
job or retire the remaining IMS server. Current source is uncompiled, unlinked
and unactivated; no native query or tone command was executed.

The original libqmi VOICE schema defines Start29 Data TLV1 as actual CallID plus
one digit, Stop2a Data TLV1 as actual CallID, and actual successful response CallID
in TLV10 for both. Own code implements those facts. Continuous intent is never
rewritten to finite Burst28. Planning requires the exact fresh actual ordinary
call lifetime/session/card, active state for start and active/held for stop,
known supported family/direction and no conference/emergency downgrade. Inputs
are explicitly bounded and validated, without truncation or logging.

Start reuses the actual owned-client1e support query and NEW post-support call
read from500. BOTH29 and2a must be advertised before starting. A current UIM read
and rebuilt target plan precede the actual write; original VOICE receipt and
independent UIM receipt dependencies plus live intent/ticket/source ages still
apply on the driver queue. The control owner retains the actual QMI allocation,
call ID/lifetime/session/card and target fields, with a process-unique nonwrapping
token and the original authorization guard. An optional receipt handle is a
private cancellation lease, not a native peer credential or media object.

Eight process-wide owner slots include active and unresolved operations. Ownership
is recorded before submission. A real matched negative QMI reply or proven local
no-write admission can release a start that did not apply. Actual positive29 ACK
and matching CallID establish acceptance only. Transport error, malformed success,
unknown completion or exception preserve uncertainty. A later stop ACK cannot by
itself prove that an earlier unknown start or stop will never apply; such owners
remain quarantined, including after the observed call ends: call end does not
fence an unknown queued numeric-ID command against a later ID reuse. For a known
start/stop scope only, a newly observed ended state of the SAME call lifetime,
with a later receipt and observation than scope creation, can mark toneScopeEnded
without pretending a stop command was acknowledged.

Explicit stop checks the whole owner handle and reads the authoritative card
and a NEW actual call list on the same allocation before issuing2a. Changed
card/application/session, reused numeric call ID, missing call, unknown state,
unsupported target or any failure remains an error. It never targets an arbitrary
or foreign call. Known successful2a with matching CallID releases only a known
start/stop scope; actual ended scope is a separate result. Command acceptance,
control ownership release and acoustic/remote effect remain different facts.

Revocation cancels this service's own existing tone even after its initiating
caller disappears. Cancellation authority is the retained private owner, with
current card/call/driver receipt checks; it never permits another start or other
call mutation. The original guard is sampled by the existing own timer to trigger
one cleanup attempt. Rejected/unknown cleanup stays retained and is not retried
automatically. A later explicitly authorized Stop intent can request another
cleanup attempt. This is separate from replaying an ambiguous Start.

Burst and another Start are blocked while an owner exists. Other call mutations
first drain the owned tone rather than carrying it through Hold/End/conference
operations. The single mutation admission and actual underlying broker ownership
remain distinct from logical callback completion. A secondary10-second pending
callback watchdog revokes the logical operation with an error and retains the
actual owner/allocation; it never frees native work or accepts a late reply as
success. Ordinary periodic call refresh does not race an in-progress drain;
existing reads finish before cleanup. Async callbacks retain their own resources,
check actual identity and preserve failure/quarantine on allocation/Objective-C
exceptions.

NativeVoiceSession.stop now has a bounded completion callback. It immediately
revokes new mutation/read admission, then waits for an in-flight own tone to be
accounted for, performs at most the owned cleanup attempt, and only then calls
actual CTL ReleaseCID. Completion success requires the real release callback.
Cleanup or release uncertainty retains state/client ownership in bounded
quarantine and returns an error. It cannot become success because local state
was cleared or a buffer/transport was closed.

Controller reopen waits for that actual VOICE stop completion before stopping
UIM/other subscription consumers and closing the shared broker. Error is returned
without forcing the shared channel closed. Stop/destruction use a retained
resource chain without resurrecting the controller: original card/broker/VOICE
owners survive pending cleanup, and a failed drain does not trigger the later
close. Physical channel failure can still make cleanup impossible; that reports
error/quarantine, never a guarantee that a modem tone has stopped.

The controller's explicit continuous Start shares the actual observed UUID ->
VOICE refresh -> UIM -> call directory -> live caller/lifecycle guard chain with
Burst. Explicit Stop consumes the returned owner with the same live authorization.
Sixteen logical controller consumers and sixteen actual stop-completion leases
are bounded. Native wire/frontend tone-property envelopes and user-interface
press/release/duration policy are still not guessed or exposed. Original clients
continue their existing routing until full coherent native service ownership
exists. Command support remains separate from CTCallCapabilities/IMS/CanSet.

Focused/full source audit covers exact29/2a protocol shape, support pair and
current target/driver guards, owner/unknown result/end evidence, no-write versus
ACK semantics, cleanup admission, all controller stop/reopen/destruction paths,
client-release completion and old IMS build/bootstrap/packaging/runtime references.
Current inventory is30 components,689 manifest paths, three old rules and five
patch files. IMS still has one server patch file,13 static attach expressions,
seven callback rows and zero client replacement targets. No old rule retires.
All798 previously deleted uninstalled build products remain absent.

Only bounded source/API/ABI, AST/JSON/TOML, lexical/reference/whitespace inspection
ran. No tests, MIG generation, compiler/linker/signing, original native function,
QMI command, image/hash verification, phone operation, installation or boot ran.
Exact target ABI, X65 continuous behavior, audio/remote effects, native frontend,
full carrier/emergency/call/media/SMS/data policy and coherent independent
jobs/credentials/native ports/exclusive QMUX handoff remain incomplete. Full
migration and obsolete-path audit must precede build; install/boot still require
later explicit user authorization.

Protocol facts were read from the libqmi project's own qmi-service-voice.json.
Own cancellation and source lifetimes use this project's genuine shared
IOABP/QMUX broker, not an original process trampoline or synthetic readiness.
