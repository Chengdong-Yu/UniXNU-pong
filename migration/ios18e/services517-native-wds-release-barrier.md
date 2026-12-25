# Native WDS release barrier517

This round continues only libpong-ims18.dylib. It corrects the independent
controller's shared-channel shutdown boundary: WDS logical withdrawal used to
return before its actual client-release callback, while reopen waited only
for VOICE/WMS. It now waits for the real owned WDS allocation/release result as
well. This is client ownership, not an asserted PDP/network stop. Full service
handoff, data cleanup and the IMS item remain incomplete; no old rule retires.

NativeWdsSession::stop now accepts an optional completion. Stop is terminal per
instance. Local admission and write/read authorities are revoked before queue
submission; duplicate completion waiters remain bounded by the existing16
callback leases and a fixed array. Quota rejection does not prevent the first
actual cleanup from being queued. No callback is invoked while holding the
admission mutex. Logical withdrawal still reports source failure and clears
public observations, but it keeps the actual client token and port lease until
the real CTL ReleaseCID callback. An error keeps those owners quarantined and
returns the real error. Repeated Stop does not retry a failed release or issue
duplicate releases. Successful release is checked against the exact captured
allocation; only then can the native-client lease flag be cleared.

The allocation race is also corrected. A Stop while AllocateCID is pending
waits for that actual callback. It records any real allocated client before
testing logical cancellation, then releases that precise allocation through
the same completion path. An allocation error cannot prove absence of remote
ownership; its lease/error remains retained instead of authorizing shared close.
Submission exceptions fail the operation and preserve uncertain ownership.
Startup callbacks keep their real leases until actual completion, not merely
until a logical cancellation or timer.

The controller revokes pending work immediately, starts independent cleanup,
and waits for WDS, VOICE and WMS completion before stopping shared UIM and
closing the broker. Reopen reports any actual release error rather than
continuing to a new channel. Stop/destruction retain the dependencies through
the same callbacks. The original public controller Stop still returns no
physical success result; this change strengthens its internal ordering.

Because WDS/WMS instances now have terminal Stop, explicit successful reopen
constructs their replacements only inside the actual shared-close success
callback. Both replacements are constructed before publication. Every
concurrent WDS pointer read now uses atomic_load and replacement uses
atomic_store, matching the WMS lifetime boundary already established. A request
retains its exact owner; current controller/source guards prevent an old read
or command from crossing the reopen epoch. New WDS observation still reaches
the existing own IP-configuration consumer. No automatic network connect,
profile/APN choice, address/route/DNS write or native port activation is added.

ReleaseCID remains distinct from StopNetwork and observed network effect.
The port lease's networkPossible flag is never cleared by this Stop path. An
owned or uncertain bearer therefore keeps its mux/family quarantined even
after successful CID release. Reopen cannot treat that mux as free. Actual
disconnect/effect confirmation and native IP ownership retirement remain
separate requirements for full network cleanup and coherent service handoff.
This barrier is not a substitute for those requirements and does not complete
data, SMS, calling or IMS migration.

Encoder investigation corrected a prior tentative target: the function
previously identified as a possible encoder provider actually gates reading
stored SIM SMS by real3GPP service, a read-enabled setting and an existing
transport. The actual encoder-selection writer reads carrier MessageFormat
PacketFormat/CSFBFormat as well as native transport/IMS policy. A RAT or WMS
bit alone cannot supply it. No guessed encoder, packet-format default from an
incomplete carrier dictionary, native-ready Boolean or inbox ID-to-index map
was added. This source work leaves the full native encoder/private-network/
IMS readiness and original notification migration explicit and unfinished.

Focused/full source audits check real allocation-before-cancellation ordering,
retained client/port ownership, exact release completion, bounded waiters,
no premature native/network flag clearing, controller WDS/VOICE/WMS barriers,
post-close atomic replacement and existing native WMS/SMSC/DTMF/carrier paths.
Old source/build/bootstrap/package/runtime selections are still inventoried.
There are31 components,74 recursive code files and707 manifest paths with none
missing. New components have no injection sites. Three old rules/five patch-site
files remain; IMS retains one server patch source,13 static attach expressions,
seven callback rows and zero original client replacement targets. None of its
five complete retirement conditions is met. All798 deleted products remain
absent and there is no current migration build candidate.

Only bounded source/ABI, AST/JSON/TOML, lexical, reference and whitespace review
ran. Source remains uncompiled/unlinked/unactivated and runtime unqualified.
No C++ semantic/native-client/firmware/hardware validation is claimed. No tests,
MIG, compiler, linker, signing, original iOS function, native/modem request,
phone operation, installation or boot ran. Raw original ABI evidence remains
private. Full migration/obsolete-path audit must precede building; installation
and boot remain held until later explicit user authorization. The other
injection/hardware items and two documented Sheng page corrections remain
in the full goal.
