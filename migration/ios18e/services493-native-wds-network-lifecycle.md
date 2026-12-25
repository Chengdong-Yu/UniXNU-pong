# Native WDS network lifecycle493

This round continues the remaining libpong-ims18 server migration. The new
NativeWdsSession owns a genuine WDS client for one explicit subscription,
mux and IP family. It supports actual client setup, packet-state/current-address
reads, explicitly guarded profile connect and targeted disconnect. Its controller
methods are internal own-service operations. No native IPC, launch job or
background action invokes a network mutation in this stage.

The existing UniXNU QcomBaseband PDP/IOKit boundary and Pong implementation were
reviewed first. Pong's native pdp_ip0..3 interfaces already observe actual WDS
mux/family/start/stop/status traffic under their real client owner and combine
that with actual WAN hardware readiness. The new session uses that same channel,
embedded endpoint4/interface1 and explicit mux1..4. No Coachz IPA MMIO or endpoint
numbers are transplanted. No kernel userspace patch, custom readiness writer,
interface-address fiction or replacement original data client is introduced.

Setup allocates service1, binds an explicit WDS subscription1/2/3, confirms it
with GetBindB0, binds the real mux endpointA2, selects IP family4/6 with4D and
registers actual extended-IP-change indications. A final newly submitted UIM
status checks the same ready selected application and actual card/channel.
Setup success means these actual client commands completed; it does not report
network connection, configured native context, address installation or data flow.

The state source reads PacketServiceStatus22, and only for an actually connected
state reads CurrentSettings2D. It requests profile identity, IPv4/IPv6 addresses,
gateways, DNS, MTU and family, excluding credentials. The parser preserves absent
fields, actual address bytes, prefix lengths and raw status. Status0 is unknown,
1 disconnected,2 connected,3 suspended and4 authenticating; they are not collapsed
into a successful connection. Final actual UIM and source-revision checks reject
state changed during the read. Actual disconnect/configuration-change indications
withdraw old settings, and fifteen-second source expiry removes stale state.
No interface, route, DNS store or socket address is configured in this component.

Connect requires an explicit current internal profile inventory/index plus a
mandatory live authorization callback. Before the actual Start20 it checks fresh
actual profile proof, independent subscription/card/channel and selected UIM,
known enabled non-emergency3GPP profile/PDP family compatibility, and an actual
disconnected state. Missing policy fields are errors, not inferred permission.
It sends only the reviewed profile index and IP family, without APN/credential
substitution or autoconnect. The actual driver write rechecks the nonwrapping
mutation ticket, deadline and live authorization, complete state-read receipt
fence, and actual profile-client/UIM receipt dependencies.

Disconnect targets only a nonzero non-wildcard handle returned by this client's
actual successful Start20. No all-handles request or default session is selected.
It repeats actual state/UIM admission and live authorization at write. Both
mutations keep command acceptance separate from a newly observed effect. A
matched current negative QMI result is a rejection with its actual error/cause;
a timeout or ambiguous transport failure leaves acceptance unknown and prevents
automatic repeats. A successful Stop result is parsed, not inferred from a
callback without an error. Post-ACK query errors remain state errors. Start's
observed connected/profile/family effect is not address installation or packet
success; these require their actual native consumer and hardware evidence.

There are sixteen callback leases admitted before queue submission, retained
through actual transport/card callbacks, including canceled or timed-out work.
One mutation is admitted at a time. Setup/mutation have thirty-second deadlines,
state reads fifteen seconds and individual wire requests five seconds. Session,
read and mutation authority are checked at actual driver submission. Source
receipts, epochs and client allocations are not replaced or reused on exhaustion.
Stop immediately revokes submission, withdraws state and releases this real
client; it does not claim that a network was stopped. Late allocations are
released through the actual broker result.

Eight process-wide mux/family reservations prevent this implementation from
creating concurrent local owners. Ownership remains through actual ReleaseCID.
If allocation/release is unresolved or a Start may still have a surviving network,
the reservation remains bounded quarantine. A logical client release alone is
not proof of network disconnect. Reservations do not solve external CommCenter
or QMUX ownership: the final native-port/transport handoff must be coherent
before activation and may not forcibly close another owner.

The controller owns one explicit network component and exposes prepare, refresh,
connect and disconnect only internally. Mutations combine the caller's live
authorization with the controller's existing nonwrapping lifecycle epoch, so
stop/reopen invalidates queued work. The session also serializes submission
against stop with its own nonwrapping admission epoch; already queued reads or
commands cannot be admitted into a restarted allocation. Admission error callbacks
run after releasing that lock. Reopen, stop and destruction withdraw the session. The normal controller startup still does not prepare or connect this
network automatically. The future source recipe includes the component but no
compiler or linker runs.

This is real data-operation source, not a complete data or native emergency
service. Actual address/route/DNS consumer setup, carrier/APN selection, configured
native context semantics, full emergency policy, call/media/SMS behavior and
coherent main/jobs/credentials/Mach-port/exclusive-QMUX ownership still require
work. The old original CommCenter IMS server remains selected and none of its
patches are relocated into this component. Existing complete-only six-field
query/notification contracts still lack genuine full policy producers.

Focused and full source audits cover primary WDS message/TLV/status/address
layouts, real native PDP observation, exact connect/stop payloads, explicit
profile/UIM/receipt admission, actual result versus effect, unresolved outcomes,
leases/deadlines/ownership and all controller lifecycle paths. There are28 own
components,673 manifest paths, three old injection rules and five patch files.
No old rule retires. All798 deleted uninstalled products remain absent.

Current source is uncompiled/unlinked and the independent service unactivated;
there is no migration build candidate. Only bounded source/ABI/primary-schema,
AST/JSON/TOML, manifest/reference, lexical structure and whitespace inspection
runs. No tests, compiler/linker/signing, native target/signature/hash execution,
phone operation, installation or boot runs. Complete all migration and obsolete
paths before building; installation/boot still need later explicit authorization.
