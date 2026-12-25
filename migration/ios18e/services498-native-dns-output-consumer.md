# Native DNS output consumer498

This round continues only libpong-ims18.dylib. NativeDnsConfiguration adds a real
consumer of original system DNS configuration output and connects it to current
WDS/UIM/owned IP state through controller operation4. It does not activate the
independent service or retire the remaining original-process IMS adapter. Source
is uncompiled, unlinked and unactivated; no native request was executed.

First-party configd-1351.140.5 shows that dns_configuration_copy uses privileged
com.apple.SystemConfiguration.DNSConfiguration XPC with signed request_op0x10001,
optional proc_name and a configuration DATA reply. Its convenience sync client
retries on interruption. The own client uses that genuine COPY request directly,
with no private expanded pointer object, sync wrapper, retry, ACK, subscription
or configuration write. Original server/service authorization remains intact.
A successful dictionary without configuration is a real missing configuration,
distinct from transport failure and a valid zero-resolver configuration.

The read is asynchronous. Two original replies on the same connection must have
identical presence, generation and complete wire bytes. The oldest actual reply
receipt, taken before decoding, is retained. An internal evidence object retains
the actual parsed fields and bytes; the consumer rechecks that evidence and a
one-second maximum age before and after its final queue/native reads. Changed
metadata cannot inherit an earlier real observation. No cache read renews time.
Two equal observations are not an atomic resolver selection or continuity proof.

The own bounded parser reads the raw original pack(4) wire format. The48-byte
configuration record plus attribute/padding lengths yields a56-byte header;
the96-byte resolver record plus attributes count yields100 bytes. Version and
generation are native little-endian values, while counts, flags and attribute
lengths use network order. Pointer placeholders must remain zero and are never
dereferenced. The original creator/expander declarations and a source-only field
layout calculation establish these offsets, not a call to original target code.
Exact22G100 binary/runtime compatibility still needs future qualification.

Wire input is limited to1MiB,256 resolvers,16 addresses per resolver,8192 total
attributes and64KiB strings. Every attribute extent/alignment/type, record count,
string termination/UTF8, address extent/family, class/flag correspondence and
original pointer-padding count is checked. Unknown extensions remain errors.
The native interface-name attribute has an explicit byte length and does not
necessarily include a terminator; the parser handles this separately. Original
search/sort attributes are validated even though these private summary models do
not expose them. Exact wire bytes retain all original data privately for double
reply equality. No binary dump, domain, identity or resolver list is logged or
persisted.

Sixteen read leases are admitted process-wide before queue submission and stay
held through actual native reply callbacks, including callbacks pending after
user timeout/stop. Each operation has a five-second total consumer deadline and
no automatic retry. A native disconnect or error cancels that connection and
cannot become an empty configuration. Native cancellation is asynchronous:
32 process-wide connection leases remain held until the original XPC finalizer,
with a required non-null finalizer context. Own timers are canceled on permanent
stop; constructors only set up own queues/timers and perform no IPC.

Controller operation4 retains its existing sixteen-call data consumer lease,
refreshes actual WDS, samples current UIM and keeps the live caller/controller
lifecycle guard through the DNS reply and final IP callback. DNS then reaches
NativeIpConfiguration only with actual producer evidence. The accepted own
address service, same actual WDS configuration, current publication values,
real kernel address, source freshness and both caller/publisher grants/tickets
are checked. Publication values are read before and after comparison. Failed
sources, lost publication/address/authority and allocation errors preserve
errors and normal own withdrawal behavior.

Scoped result matching requires original kind2, actual interface index/name,
exact original configuration ID Scoped: <own UUID> 0 and the actual same-family
WDS server list. Default-list comparison requires original kind1 with explicit
Default: 0 ID, not the first arbitrary regular/supplemental resolver. Missing
Default stays unknown; duplicate Default is an error. Nonempty options/domain,
alternate ports, different family/scope or different address order cannot become
a plain matching resolver. These facts only mean actual configuration/list
matches. The default record does not carry an own ServiceID and equal addresses
cannot establish service ownership, precedence or a completed DNS query.

New observation flags distinguish snapshot received, configuration present,
scoped own-service list match and optional default-list equality. Actual native
generation/oldest receipt are separate from original modem/card source times.
Existing timer/source/configuration/cleanup paths clear prior route/DNS summary
facts so later unrelated replies do not carry stale observations. No DNS query,
reachability check, packet test, route/global-state writer, ACK or resolver
selection override is introduced.

Focused/full source audits check original COPY operation/key/service and class
wire facts, parser/data/error boundaries, native finalizer and callback leases,
actual current controller consumers, producer evidence and final source guards,
old injection references and future build selection. Current inventory is30 own
components,686 manifest paths, three old injection rules and five patch files.
IMS still has one server patch file with13 static attach expressions, seven
callback rows and zero client method targets. No old rule retires. All798 deleted
uninstalled products remain absent.

Only source/API/ABI reads, AST/JSON/TOML, lexical/reference/whitespace inspection
ran. No tests, MIG generation, compiler/linker/signing, original target/API/XPC
call, image/hash verification, phone operation, installation or boot ran. Actual
DNS resolution, runtime qualification, full carrier/emergency/call/media/SMS/data
and coherent independent jobs/credentials/native ports/exclusive QMUX handoff
remain incomplete. Finish all migration and obsolete-path audit before building;
installation/boot still require later explicit authorization.

Primary source facts were read from Apple configd-1351.140.5 dnsinfo_copy.c,
dnsinfo.h, dnsinfo_private.h, dnsinfo_internal.h, dnsinfo_create.c,
dnsinfo_server.c and libSystemConfiguration_client.h/.c; the original IPMonitor
DNS producer supplies Scoped/Default configuration IDs. Private source/ABI dumps
remain local and are not added to the public source manifest.
