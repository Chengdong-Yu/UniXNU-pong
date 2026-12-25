# Native QMI pre-write rejection evidence503

This round continues only libpong-ims18.dylib. It moves the no-submission decision
to the actual owned broker/channel rejection boundary, and uses that evidence in
continuous-tone ownership. It does not add another IPC endpoint, modify an
original process or retire the IMS adapter. Source is uncompiled, unlinked and
unactivated; no driver/modem/native target command was executed.

Review found that a VOICE caller-side guard-executed flag is not proof that the
IOABP write method was invoked. After a guard succeeds, the channel can still
reject a changed VOICE receipt or UIM dependency, a closed allocation or exhausted
admission. Conversely, an error after invoking the driver cannot establish that
nothing was submitted. Error domains alone cannot represent both situations
reliably. The old guardPassed state and the tone owner's use of domain-name
heuristics for local submission have been removed.

QmiMessage now has an optional private QmiNoWriteEvidence object used only for
local callback results. It is never decoded from a QMUX frame. Only the actual
NativeQmiBroker and NativeQmiChannel rejection producers can construct it; the
constructor is private. It retains the exact service/CID/channel/allocation token
and opcode of the rejected request. The checking function requires those actual
nonzero identity fields and the matching callback message to contain no modem
service/CID/transaction/opcode/indication, source receipt or TLVs. This local
rejection is therefore not a fabricated negative modem reply or successful frame.
The original NSError remains unchanged.

The broker creates evidence only when it rejects request ownership before
forwarding to its channel. The channel creates it for stale ownership, invalid
input/limits/closed transport/transaction exhaustion, live-guard rejection, VOICE
receipt-fence rejection and independent-client dependency rejection before any
IOConnectCallMethod invocation. A single reviewed reject helper covers those
pre-write branches. Actual CTL operations keep their existing paths and no
control transaction or QMUX wire layout changes. If evidence allocation fails,
the caller gets the actual memory error without evidence and remains conservative. The before-driver
frame/transaction/pending-node allocation path is also caught: the local callback
is retained until pending insertion succeeds, so a node allocation failure cannot
lose the actual rejection callback by moving it into a failed insertion.

The actual IOABP method2 invocation remains the decisive boundary. Its return
error carries no noWrite object; pending timeout, connection stop, release abort,
late/foreign replies, matched real QMI result and malformed remote data do not
construct it. Calling a guard is no longer treated as reaching that boundary.
No interpretation of driver failure, response timeout or local callback turns
an unknown command into a proven absent write.

Continuous Start29 can release its just-created owned attempt when the actual
error callback carries matching pre-write evidence. The same rule handles a
late no-write rejection after the logical attempt already timed out: it may
retire only that exact retained owner, without invoking its completed user
callback or accepting a late modem ACK. Real matched QMI rejection remains a
separate actual negative reply. Positive29 acknowledgment still needs the real
CallID and never proves tone/audio/remote effect. Any error after driver invocation,
unknown completion or malformed reply retains unknown ownership.

For Stop2a, local no-write evidence preserves the already existing tone scope;
it does not mean the tone stopped. Actual matched negative QMI result also
retains that scope and error. A malformed positive reply or mismatched CallID
now explicitly marks uncertainStop, even when the transport error argument is
nil. Such malformed success cannot be released later merely because another
stop ACK arrives. The earlier rule retains unknown queued numeric-ID commands
through later ACK or observed call end, preserving the actual unresolved client
and shared-channel ownership. No automatic retry or false completed teardown is
introduced. Explicit native End/EndAll still use their independent guards and
separate cleanup status from502.

A bounded search of stored native ABI evidence found the original DTMF backend
symbols and tone-property dispatch but no additional qualified frontend send
schema. The existing native APFS tool was inspected: it itself requires macOS
read-only image mounting. hdiutil's actual attached-image inventory confirms no
OS/SystemOS image attached elsewhere, and the existing administrator process
remains live. No duplicate prompt, password access, alternate filesystem parser,
image extraction/verification or target-function execution was performed. Source
work proceeds without claiming the missing exact native frontend qualification.

Focused/full source audit covers all real evidence construction sites, exact
client/opcode binding, absence of remote-frame fields, all rejection branches
before the driver, no proof after invocation or timeout, allocation-failure
conservatism, actual tone consumers, late callback behavior, uncertainty and
remaining old build/bootstrap/packaging/runtime selections. Current inventory
is30 components,691 manifest paths, three old rules and five patch-bearing files.
IMS still has one server file,13 static attach expressions, seven callback rows
and zero client replacement targets. No old rule retires. All798 previously
deleted uninstalled build products remain absent.

Only bounded source/API/ABI, AST/JSON/TOML, lexical/reference/whitespace inspection
ran. No tests, MIG generation, compiler/linker/signing, original target/driver/QMI
command, phone action, image/hash verification, installation or boot ran. Exact
runtime, native frontend/duration, unknown-command recovery, full carrier/
emergency/call/media/SMS/data and coherent independent jobs/credentials/native
ports/exclusive QMUX handoff remain incomplete. Complete all migration and
obsolete-path audit before building; install/boot still need later explicit
user authorization.
