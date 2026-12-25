# Native kernel route observation497

This round continues only libpong-ims18.dylib. NativeIpConfiguration adds an
explicit read-only route observation consumer, reached through controller
operation3 after an actual WDS refresh and current UIM confirmation. It does not
retire the remaining IMS server, activate a service, change route policy or patch
an original process. Source remains uncompiled, unlinked and unactivated.

The implementation follows the selected xnu-11417.140.69 route sysctl source,
not a host-derived structure guess. NET_RT_DUMP2 returns RTM_GET2 messages whose
rtm_index is the actual route interface index. Native socket-address records are
rounded to32-bit boundaries, even on arm64e. A zero-length mask consumes four
bytes; masks may be trimmed after trailing zeroes and private scopes are removed.
The parser handles these cases and rejects inconsistent version/type/length/
address-bitset/truncated records. Future static assertions check the reviewed
92-byte rt_msghdr2 layout and key offsets. No compiler was invoked to check them.

A family-specific sysctl size query and one actual dump read are bounded to1MiB
and4096 records. The implementation does not retry a growing table or accept a
partial failed read. Matching results are bounded to32 routes. Only usable /0
routes on the retained actual interface index are counted; host, reject,
blackhole, condemned, dead and down records cannot become positive facts. Actual
IPv4/IPv6 gateway bytes must match WDS configuration. A direct route requires the
actual AF_LINK index. IPv6 link-local gateway scope is checked against the real
interface before normalization, following selected native source. No routing
socket is opened and no add/delete/control request is sent.

The reader distinguishes scoped and unscoped matching default-route presence.
Two complete dump reads must return equal sorted matching route facts. Changes
to unrelated routes are not treated as changes to the matching set. This is
bounded observation, not an atomic global routing snapshot, a route lookup for
an arbitrary destination or proof of routing precedence. A route can have been
created by another native owner; its observed presence is not attributed to the
owned publication merely because it matches the interface and gateway.

Original IPMonitor separately publishes State:/Network/Global/IPv4 or IPv6 with
PrimaryService and PrimaryInterface. The owned fixed configd reader reads that
output before/between route snapshots and requires equal actual results. The
unpredictable own ServiceID must match to report selected=true, with the matching
actual interface. A real different service gives false. Native NoKey keeps this
selection unknown instead of inventing a negative policy result. The original
IPMonitor source shows that publishing this state and applying kernel routes are
separate actions; neither input is substituted for the other. Global state is
read only. Existing publication continues writing only own UUID service keys.

Before reporting any route facts, the consumer checks its current accepted own
address service, exact live publication readback, actual kernel address, WDS/UIM
source age/revision and caller plus retained publisher authorization/tickets.
The oldest actual route and native primary receipts must still be within one
second after all source/queue reads. RouteReceivedAt and primaryReceivedAt keep
those actual receipts; receivedAt remains the original modem/card evidence and
is never renewed. Timer/source change/apply/publish/address observation/cleanup
clear older route flags rather than letting an unrelated later callback carry a
past route result as if current. Malformed/unknown/permission/transport failures
remain errors, and loss of address/publication/authority withdraws publication.

The explicit controller operation3 uses the existing sixteen-call consumer lease
and original real network/UIM chain. The IP consumer retains its own sixteen
prequeue callbacks and single-shot completion. Own original configd sessions,
unknown-write quarantine and eight mux/family ownership slots from496 remain.
Constructors perform no sysctl, service lookup or RPC. No native wire selector,
main/job/port or exclusive-QMUX handoff has been selected.

Actual DNS configuration is still pending. Its first-party dnsinfo API/header
was located during this round, but a resolver input list is not a selected DNS
configuration and the pointer/packed ABI is not assumed qualified. Route snapshot
and primary selection facts also do not establish DNS reachability, packet
traffic, active media, native emergency context or complete six-field capability.
Exact22G100 binary/runtime and future static-layout assertions remain unqualified.
Two equal samples can miss an intervening change; this limitation is preserved.

The bounded Sheng/UniXNU scripts/HAL/package/docs search found no matching route
reader in those searched areas; it is not proof that every upstream component
lacks one. The genuine selected kernel sysctl and original IPMonitor consumer
remain the implementation boundaries. No upstream function or original target
binary was executed.

Focused/full audits cover actual selected kernel source alignment/record/index
semantics, only read sysctl calls, bounded parse/error behavior, matching gateways,
original primary-state read-only provenance, controller consumers, actual source
and receipt checks, stale result withdrawal and existing old IMS references.
There are29 components,683 manifest paths, three old rules and five patch files.
IMS still contains one server patch file,13 static attach expressions, seven
callback rows and zero client replacement targets. No old rule retires. All798
previously deleted uninstalled products remain absent.

Only source/API/ABI, AST/JSON/TOML, lexical delimiters, references and whitespace
were inspected. No tests, MIG generation, compiler, linker, signing, original
native target calls, sysctl/device queries, image/hash verification, installation
or boot ran. Complete all migration and obsolete-path audit before building;
installation and boot still need later explicit authorization. Full native
carrier/emergency/call/media/SMS/data and coherent independent ownership remain
the requested objective.
