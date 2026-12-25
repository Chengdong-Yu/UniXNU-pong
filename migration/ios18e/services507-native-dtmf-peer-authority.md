# Native DTMF peer authority507

Current source follow-up: [508 per-call Type](services508-native-call-scoped-dtmf-type.md)
reconnects Type only to proof-qualified own call-model lifetimes. The incorrect
global producer stays deleted; Start/Stop/SendNow remain ENOTSUP. Status below
records this earlier source stage, not complete current DTMF behavior.

This round continues only libpong-ims18.dylib. The own raw native call server now
provides a bounded authority lease for an actual accepted legacy Start intent.
It addresses the authority gap between a short native one-way request and a
continuous operation which can outlive that request. It does not choose a call,
change native Type, start a tone or complete the native DTMF frontend. The506
removal of the incorrect controller-global Type producer remains in force.

LegacyCallInvocation.retainDtmfAuthority accepts only that immutable actual
DtmfSet/Start/phone request, with a present parsed scalar and current real
phone6/SPI3/audit-backed legacy boolean authority. Each invocation can request
once. The process32 admission counter is acquired before dispatch and includes
pending work, old server instances and any backend-retained guard/quarantine.
The counter is released only when the actual lease object is destroyed.
Rejected callbacks also retain their lease through actual callback completion.
Each accepted peer can have only one retained lease, including a revoked one
which the backend has not actually released; a later Start does not reuse it.

The server binds the original request ticket, its exact accepted connection,
peer lifetime, server lifetime and original intent lifetime again on its queue.
It attaches the existing genuine audit-token/RunningBoard observer even when
there are no notification subscriptions. A successful observer constructor is
not readiness: authority is handed over only after the actual initial running
callback. The existing five-second initial observation deadline applies.
Before handing the lease to the handler, both the original invocation and the
lease recheck live authority on the handler queue. A failed initial observation,
cancelled/finished request, peer close or timeout cannot hand over a live lease.

Before original request completion, its original30-second deadline still limits
the lease without waiting for the periodic timer. An actual successful final
server admission marks that request completed and allows its separate authority
to continue, subject to the exact live peer, server, native process and current
phone grant. This is software intent admission, not modem acceptance or media
success. Request failure revokes its intent immediately on the winning failure
completion; final server errors/timeouts also revoke it. The final native reply
path additionally checks the peer lifetime, closing an existing queue-hop gap.
A successful request does not confer a reusable global phone capability.

LegacyDtmfAuthority.authorization retains that exact lease for the existing own
backend guard boundary. Every check requires its unretracted intent, original
pending deadline or completed status, live peer/server, actual native process
readiness and a fresh audit-backed phone grant. It never uses PID, UID, name or
caller-supplied identity as permission. authorizeStop additionally requires the
actual current Stop invocation and the same connection plus exact peer/server
lifetime objects. A new connection from the same PID or executable cannot stop
another lease through this interface. Explicit revoke withdraws future authority
only; actual stop/ownership release still requires the backend's existing real
completion or quarantine rules. No callback fabricates a stopped tone.

The process observer remains retained while notifications or an actual tone
lease need it. Removing event subscriptions cannot drop the tone observer.
Native suspension/exit/identity failure still revokes the peer immediately,
before the server queue callback; service stop revokes the server immediately.
Idle observer ownership is released after both subscriptions and actual lease
references are gone. The original observer's native invalidation/quarantine
accounting remains unchanged.

This source API is connected to the actual accepted-invocation/server queues.
The current legacy property handler still returns ENOTSUP for all property
intents and does not call this API or send a tone before genuine target/type/
carrier/queue policy is implemented. The separate explicit backend tone APIs
retain their real ownership and permissions. No new Mach port, provider, job,
bootstrap/package selection, native successful property reply or native image
modification was introduced. Current source is uncompiled and unactivated.

Additional original ABI investigation found the genuine TelephonyProviderDelegate
CallKit action path: it obtains CXPlayDTMFCallAction.callUUID, digits and type,
then forms its separate internal SendDTMF request; type2 and3 set distinct pause
flags. This is a real explicit-target path, separate from the legacy no-UUID
property. It does not prove that a normal native action means finite QMI Burst,
or authorize adding fields to the legacy envelope. Genuine provider ownership,
queue policy and its consumer remain required. No CallKit action was executed
or automatically fulfilled. The attempted default xcrun SDK-path read reported
that no iphoneos SDK was selected; no compiler or target function ran.

Audit covers the concrete lifetime/quota/initial callback/queue-hop/identity/
request-failure/timeout/close/stop/idle-removal paths, retained legacy authority
and506 global-state removal, plus all old injection source/build/bootstrap/
package/runtime references. Inventory is30 components,72 recursive userland code
files,695 manifest paths with no missing files, three old rules and five patch
files. IMS has one server patch source,13 static attach expressions, seven
callback rows and zero client replacement targets. No old rule retires; none of
its five full retirement conditions is complete. All798 deleted uninstalled
products remain absent and there is no current migration build candidate.

Only source, bounded read-only ABI, AST/JSON/TOML, lexical/reference/whitespace
inspection ran. No tests, MIG/compiler/linker/signing, original target/native
command, modem request, device operation, installation or boot ran. Successful
source inspection is not C++ semantic, hardware or native client qualification.
Full migration and obsolete-path audit still precede any build; install/boot
remain held until later explicit authorization. Full carrier/call/emergency/
media/SMS/data and coherent native service ownership remain incomplete. Raw
Apple ABI dumps stay private.
