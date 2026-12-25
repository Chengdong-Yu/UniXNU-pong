# Native NSXPC subscriber lifetime486

This round stays on libpong-ims18. Modern native NSXPC notification peers now
use the same genuine RunningBoard lifecycle implementation as legacy call
subscribers. Original Foundation auditToken returns the full32-byte peer token;
processIdentifier is only its process lookup key. Runtime build, original class
module, method encoding and struct extent checks guard these reviewed getters.
No private ivar or underlying XPC pointer is extracted.

The shared observer records one actual admitted audit token before process
lookup, then requires both the current native connection token and each actual
RunningBoard process/update token to agree. The original raw XPC frontend uses
this same path and keeps its existing separate public-event policy query.
Foundation connections are weakly retained to avoid an owner/observer cycle.
Missing or unsupported native ABI, a lost connection and actual identity change
remain errors; absent fields never become a process grant.

Modern registration starts observation only while the accepted peer has
notification selectors. Last-selector withdrawal, close and native connection
invalidation stop it. Source failure immediately clears the existing atomic
admission flag used by asynchronous IMS-setting guards before queued cleanup.
A successful first actual update has a registration epoch; queued readiness
from an old source cannot revive a stopped peer or its subscriptions.

Actual incoming snapshots are retained while the initial native state is
pending. They are released for delivery only after a matching observed source,
with existing model/source-age checks. Each native subscription, capability,
signal and IMS notification checks source authority again immediately before
sending. Native remote-proxy errors now close and invalidate the actual peer
rather than being ignored. Existing original per-request fine-grained grants
and model classes are retained.

The five-second initial-source deadline now belongs to a single observer timer
on an independent queue. It can revoke even if native setup has not returned.
Only a real update marks observed; callback processing after the actual deadline
cannot establish success. All created timers are resumed before publication,
and success, stop, revocation and destruction cancel them. Timer cancellation
never releases unresolved native monitor ownership.

The process-wide observer cap is64, covering the actual32 legacy and32 NSXPC
peer limits together. This includes setup, disconnected state, former server
instances and bounded native-removal quarantine. Admission still occurs before
queue submission. Native state and quota remain retained through actual
invalidate; timeout or an exception cannot claim a completed unsubscribe.
Native callbacks stay weak and their function object immutable. Monitor state
and configuration remain confined to their owning serial queue.

The current IMS item is still incomplete. Full carrier activation/personality
and parent/final overlay composition, emergency APN/configured data, original
six-field/TU consumers, call/media/SMS/data and coherent main/jobs/credentials/
Mach-port/exclusive-QMUX ownership are required before old paths can retire.
This adds no new native endpoint or bootstrap selection. Three injection rules
and eight patch-site files remain, with no old rule retired. Two explicitly
requested Sheng file-page corrections remain separately documented.

Focused and full source audits cover both actual observer callers, original
identity ABI evidence, timer and ownership boundaries, every supported modern
notification send, current mutation revocation and old IMS active selections.
There are26 own components and665 manifest paths. All798 deleted uninstalled
products remain absent. Source is uncompiled/unlinked and the independent
service unactivated; there is no migration build candidate. Only source/ABI,
AST/JSON/TOML, reference/manifest and whitespace inspection runs. No tests,
compiler/linker/signing, target/signature/hash execution, phone operation,
installation or boot runs. Finish migration and obsolete-path audit before
building; installation/boot still require later explicit authorization.
