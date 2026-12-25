# Native capability notification contract490

This round continues libpong-ims18. The independent listener now supports the
original callCapabilitiesChanged:capabilities: subscription and object-pair
notification ABI. It uses the same original CTCallCapabilities producer as the
query; no retired CSD callback hook or client model replacement is recreated.

The producer returns its six complete known values to its own consumer only
after successful model construction and final freshness checks. The listener
compares those six values, excluding receipt-only changes. First qualified
state or an actual value change can send a model. Initial missing evidence
sends none. If a previously delivered complete model can no longer be built,
the listener closes and invalidates that peer rather than sending a default
false model or retaining an authoritative claim indefinitely.

The source owns an immutable reviewed native-slot mapping, accessed through
its own handler. The original subscription context is constructed by that
handler. Native model source age is checked again after context construction;
SPI and process-lifetime authority are checked at send. All six comparison
values come from the complete-only producer, not a peer payload or reflection
of partially initialized native properties. Receipt refresh alone cannot
produce another capability-change notification.

Subscription replacement and peer close clear the comparison state. A newly
added capability selector re-evaluates the latest actual snapshot through the
existing native RunningBoard establishment gate. Existing original request,
notification SPI and actual remote-proxy error withdrawal remain. This adds
one supported native selector, yielding six supported selectors at five actual
notification-send expressions. Every send expression checks current authority.

The original composed-protocol ABI guard is shared by query and notification.
It checks required and optional declarations with bounded unique parent
traversal, original void/context ABI and a completion block for the query or
ordinary capability object for the notification. The actual original delegate
protocol remains the remote NSXPC interface; original secure classes delimit
its context and capability payload. No new original-process patch is added.

Current source still supplies only actual WiFi input to the shared policy
constructor. Qualified carrier, filtered emergency APN and configured-data
producers remain absent. Thus the current all-six-known gate still prevents
successful models and positive capability notifications. Query and notification
contracts are present in source, while their real producer integration is
incomplete. They are not a complete replacement service and do not satisfy the
old server's retirement gate. Full native carrier/personality/call/media/data/
SMS and coherent service ownership remain required.

Focused and full source audits now distinguish both native contracts being
present from producer completeness. They cover original selector category3,
object-pair ABI, shared factory call, complete-value output ordering, change
comparison, first-unknown versus delivered-state withdrawal, subscription
reset, real source age, SPI and every actual notification send. Earlier client
restorations and CommCenter-only remaining server selection remain intact.

There are26 own components,666 manifest paths, three injection rules and five
patch-site files; the IMS item still has one old server patch source and zero
client replacement targets. No old rule retires. All798 deleted uninstalled
products remain absent and there is no candidate. Source is uncompiled/unlinked
and the service unactivated. Only source/ABI, AST/JSON/TOML, manifest/reference
and whitespace inspection runs. No tests, compiler/linker/signing, target/
signature/hash execution, phone operation, installation or boot runs. Finish
all source migration and obsolete-path audit before building; installation/boot
still require later explicit authorization.
