# Native termination after tone cleanup failure502

This round continues only libpong-ims18.dylib. Review of the501 implementation
found a real conflict: failed or unknown owned-tone cleanup aborted an independently
requested native End/EndAll before that call operation reached its own actual
source/target/authorization boundary. The source now keeps those explicit
termination intents independent, with separate cleanup evidence. It does not
release an unknown tone, invent native call success, expose another operation or
retire the old IMS server. Source is uncompiled, unlinked and unactivated.

Only the existing public End and EndAll wrappers opt into explicit termination.
They first request cleanup of this service's own tone. If cleanup fails, the
failure is retained but does not replace the requested hangup result. The backend
still requires a NEW actual call-list command after cleanup, current authoritative
UIM, the original exact target lifetime or full-cohort plan, live phone/user-intent
admission, lifecycle ticket and actual driver VOICE receipt/UIM dependency gates.
Failure of those prerequisites remains an error without sending End. Dial,
Answer, Hold, Resume, Swap, Conference, Burst and Start do not acquire this
cleanup-failure continuation rule.

This new call read is required even after a successful Stop2a response: that
response advances the actual VOICE receive counter. Reusing the preceding call
snapshot would fail the original fence, while relaxing the fence would lose the
real call-state invariant. continueAfterToneDrain therefore waits for a new
post-cleanup command, using afterCurrentQuery=true when a query is already in
flight. The exact actual call-list receipt remains the driver fence. The live
native peer guard is checked again after queue hops and before the real write.

The native one-way targeted End and EndAll consumers also have an explicit
refreshForTermination source read. It waits for an in-progress cleanup to return,
then requests actual new calls even when that independent cleanup failed. A
cleanup-busy result is not allowed to drop the native hangup before its actual
read. Sixteen read leases are admitted before queue submission and held through
the real callback chain; existing four cleanup waiters and bounded native
transport ownership remain. Other original controls retain their existing read
path and operation-specific policies. No original frontend fields are guessed.

VoiceCommandReceipt now carries an optional VoiceToneCleanup record containing
the actual private owner, whether ownership was actually released, whether a
known scope ended and the real cleanup error. The original command message,
acceptance/rejection, CallID and post-command state error stay separate. The
existing native End frontend continues using the actual End result; a failed
Stop2a is never converted into an End rejection or attached to a native call
control-failure event. End or EndAll acceptance never releases an unknown queued
tone command or its retained client ownership.

Single-call End additionally reports endEffectObserved only from the actual
same-ID AND same-lifetime post-ACK call record, matching session/card generations,
newer actual frame, receipt time and source age. Missing/reused numeric IDs,
read errors and unobserved disappearance remain unknown/error, not an invented
Disconnected event. A real state9 gives true; a still-live same call gives false.
The actual ACK and observed call effect remain distinct. EndAll keeps its
existing whole-cohort effect checks rather than replacing them with a zero-count
or local callback assertion.

Review also found that the501 pending Stop watchdog could finish the newer End
that was waiting for that cleanup. It now completes cleanup waiters and preserves
the independent termination admission. The tone cleanup's ten-second logical
phase deadline includes waiting for existing reads/pending work and new card/call
prerequisites. A nonwrapping drain epoch invalidates callbacks after that logical
phase ends, so an old card/list callback cannot submit another Stop. The Stop
write checks its immutable captured deadline and atomic drain authority on the
driver queue, so queue hops cannot revive an expired cleanup or read mutable
private-queue deadline state. A timed-out Stop that
might have been submitted remains unknown/quarantined; late replies cannot become
success or free the retained native owner. This logical bound is not physical
cancellation or a total End-operation deadline.

Ordinary timer revocation cleanup is serialized with admitted call mutations;
it cannot insert an untracked call query or Stop into another request and silently
change that operation's receipt. A newly explicitly authorized hangup still uses
its genuine source/target guards. Unknown Start/Stop can retain bounded owners
indefinitely; allowing independent End does not solve that unknown-command recovery
or shared-channel teardown. Existing stop/reopen/destruction waits remain, and
unknown cleanup still prevents false successful CID/channel release.

The focused/full audit covers actual End/EndAll native consumers, the restricted
continuation flags, exact retained write checks, NEW post-cleanup reads, separate
receipts, real End effect observations, pending Stop timeout/waiter ordering,
cleanup epoch/deadline and old IMS build/bootstrap/packaging/runtime paths. Current
inventory is30 components,690 manifest paths, three old rules and five patch files.
IMS still has one server patch file,13 static attach expressions, seven callback
rows and zero client replacement targets. No old rule retires. All798 previously
deleted uninstalled products remain absent.

Only source/API/ABI, AST/JSON/TOML, lexical/reference/whitespace inspection ran.
No tests, MIG generation, compiler/linker/signing, original native function, QMI
command, phone interaction, image/hash verification, install or boot ran. Actual
X65 behavior, full native DTMF frontend/duration/recovery, carrier/emergency/call/
media/SMS/data and independent jobs/credentials/native ports/exclusive QMUX
handoff remain incomplete. Finish all migration and obsolete-path audit before
building; installation/boot still require later explicit user authorization.
