# Native owned WDS drain518

This round continues only libpong-ims18.dylib. The independent WDS Stop path
now cleans a known bearer owned by its actual successful Start handle before
releasing the client. A new actual packet-status query and same-card confirmation
must prove disconnected. Unknown Start acceptance, an unknown handle, changed
card/channel, failed commands or uncertain effect retain ownership/quarantine.
No wildcard stop, another owner's handle, automatic retry or fabricated network
success is used. Native IP/service cleanup and full IMS ownership are unfinished.

The previous WDS code also confused an error domain with a no-write fact. Its
finishMutation path now uses only qmiWriteWasNotSubmitted evidence tied to the
actual client allocation and opcode. WdsNetworkReceipt records notSubmitted
separately from remote accepted and observed effect. A local guard returning a
QMI-shaped NSError does not become a modem refusal. Matched remote negative
results still require actual frame/client/channel/opcode/transaction/receipt,
complete bounded result parsing and agreement with the actual error code.

Each actual Start20/Stop21 write now has private retained outcome evidence.
It owns the exact allocation, opcode, profile, port lease and submitted flag.
Its real callback is inspected before the ordinary logical running/epoch test,
so a timeout or concurrent Stop cannot discard a late successful Start handle
or its true pre-IOABP rejection. Exact no-write or matched negative Start clears
only that attempt's possible-network flag. A real successful Start retains its
nonzero/non-wildcard handle, even after logical cancellation. An ambiguous
result does not create a handle or erase possible ownership. Pending real
outcomes are awaited before release/drain; callback/admission exceptions keep
unknown ownership rather than silently dropping the lease.

Terminal Stop still immediately withdraws ordinary mutation/read authority and
native observations. It preserves actual handle/card provenance for cleanup.
The release barrier first waits for actual allocation and outstanding mutation
callbacks. A client with no possible owned bearer follows the actual ReleaseCID
path. A possible bearer with an unresolved Start or no known actual handle
returns an error and retains its client and mux/family lease; it cannot be
stopped by guessing an ID or inferring absence from one packet-status result.

For a known owned handle, cleanup has a separate nonwrapping authority epoch
and30-second total deadline. This authority permits only cleanup of the resource
created by that exact owned client, independently of a revoked peer's authority
to start new operations. It is never accepted from native IPC. Actual UIM
CardStatus refresh must confirm the same selected application/card/channel and
provide the real write dependency. A new GetPacketServiceStatus22 then observes
the actual current state. Already disconnected can proceed to final card
confirmation. Unknown status cannot authorize a Stop or release.

Connected/suspended/authenticating state permits one exact StopNetwork21 with
TLV1 containing only the retained owned handle. The real current-client receipt
fence and UIM dependency are checked at actual IOABP submission, together with
the cleanup epoch/deadline and actual source ages. There is no all-handles value,
autoconnect setting, profile/APN choice or route/address/DNS mutation. A previous
Stop that may actually have been submitted is never resent automatically;
cleanup only reads its current effect. Exact proof that an earlier attempt
never reached IOABP is distinct from repeating an uncertain modem operation.

A successful Stop ACK is not a disconnected result. A new actual status query
must observe disconnected, followed by a new authoritative same-card UIM
refresh. A newer real owned-client indication invalidates the status receipt
while that confirmation is queued. Only fresh disconnected status with the
unchanged actual frame order can clear networkPossible and retire the handle.
Then, and only then, the existing actual ReleaseCID callback may clear native
client ownership. Connected/unknown/error/expired results keep quarantine and
return an error. The timer revokes cleanup authority on expiry; late callbacks
cannot report a second success or renew stale evidence. No cleanup polling or
mutation retry is introduced.

The total Stop deadline also covers waiting for actual allocation and mutation
callbacks; logical expiry reports an error while retaining their real leases.
Only a newly successful explicit Start with a real handle resets the per-resource
Stop-attempt marker. A later distinct owned bearer can be cleaned up without
turning an uncertain Stop of the earlier bearer into an automatic retry.

Ordinary disconnected indications now retain handle/lease ownership until a
new coherent read confirms the authoritative card. The ordinary query's
ownership retirement likewise occurs only after its final UIM confirmation.
A raw indication or a query whose post-read card check fails cannot erase the
provenance needed to clean the actual owned bearer.

This strengthens the WDS/VOICE/WMS release barriers already used by controller
reopen/Stop/destruction. It does not prove native IP address/publication/resolver
removal, all other QMI clients drained, full service takeover or modem hardware
behavior. Full network cleanup/native handoff remains required before retiring
the old IMS server. Actual SMS encoder/carrier/private-network policy, inbox/
message IDs/body/send/receive/ACK/routes, full call/emergency/media/identity and
coherent credentials/Mach ports/exclusive QMUX ownership remain in scope.

Source/focused audits cover exact no-write/negative/unknown distinctions, late
physical outcomes before logical cancellation, owned-handle-only cleanup,
separate bounded authority, real pre/post status and UIM evidence, indication
withdrawal, actual release ordering, and prior controller/WMS/SMSC/call/source
contracts. Old source/build/bootstrap/package/runtime selections remain audited.
Inventory is31 components,74 recursive code files,708 manifest paths with no
missing files and zero new component injection sites. Three old rules and
five patch-site files remain; IMS still has one server patch source,13 static
attach expressions,seven callback rows and zero original client replacement
targets. None of its five complete retirement conditions is met. No old rule
retires. All798 deleted products remain absent; no build candidate exists.

The actual Stop21 handle and status22 schemas are checked against the retained
primary libqmi WDS schema. Own code implements the bounded protocol; it does
not copy the library implementation. Only source/ABI, AST/JSON/TOML, lexical,
reference and whitespace review ran. Source is uncompiled/unlinked/unactivated
and runtime unqualified. No C++ semantic, firmware/native-client/hardware proof
is claimed. No tests, MIG, compiler, linker, signing, original iOS function,
native/modem request, phone operation, installation or boot ran. Full migration
and obsolete-path audit precede building. The latest user follow-up authorizes one clean whole-system installation
and Data erase after old original-process mutation paths are removed, their
boot-required behavior is rewritten through genuine interfaces and the obsolete
paths are audited. The corrected order is to merge UniXNU upstream first,
then prepare/build matching inputs, clean-install the system, erase Data and
boot. Startup is explicitly authorized at that milestone. This is not immediate
deployment permission. Use the newly created actual Data UUID consistently. Dirty sources are preserved; no git reset/clean
is authorized by device cleanup. The other injection/hardware items
and two documented Sheng page corrections remain in the full goal.
