# Native IP address consumer494

This round continues the remaining libpong-ims18 server item. NativeIpConfiguration
adds an actual native IPConfiguration manual-address consumer for a confirmed
owned WDS session. It uses the original add-only service IPC, not the convenience
IPConfigurationServiceCreate function: first-party source shows that convenience
function deletes an existing matching service when it encounters a duplicate.
The add-only daemon request instead returns duplicate_service without replacing
that existing service. This migration does not patch that original function or
request that another owner's service be removed.

Client-only own MIG declarations contain exactly original subsystem20000 request
20007 add_service and20013 remove_service_on_interface, with fixed16-byte BSD
interface and128-byte ServiceID arrays and an out-of-line serialized plist. All
other request numbers are skipped; there is no set/replace or remove-by-config
operation. These protocol facts and daemon semantics were checked against
Apple bootp-494.140.4, plus current first-party source for comparison. Original
CommCenter import evidence shows the IPConfiguration consumer family. The exact
22G100 daemon wire behavior is not newly device-qualified while its readonly
image mount is awaiting administrator input. This limitation is retained.

The future build generates only this narrow client and compiles it into the
owned service. Five-second MIG send/receive timeouts are declared and checked
against the first-party generator grammar and user-code emission. No MIG tool,
compiler, linker or generated client has run in this stage. There is no copied
Apple implementation, handwritten guessed Mach message or server executable.
Generated client products remain future build artifacts rather than source proof
of compilation or runtime compatibility.

Actual WDS snapshots now retain their allocation, owned Start profile/handle,
completed state-read receipt and final authoritative UIM confirmation. A shared
wdsNetworkCurrent check requires actual connected status, matching runtime
profile/family, no unresolved acceptance or reconfiguration, current selected
card/application/client/channel and original source age. Receipt fields are
captured at actual callbacks and withdrawn with status. These internal fields
are not secure-wire peer grants or native emergency/context readiness.

An explicit controller address request performs a real WDS refresh, samples
current UIM, combines the caller's live authorization with the controller's
nonwrapping lifecycle ticket and reaches the native address consumer. The
sixteen-call controller lease is retained through every actual downstream UIM
and IP callback, including canceled/disconnected work. The IP source has its
own sixteen admitted callbacks before queue submission and eight process-local
mux/family owner slots. Constructors perform no service RPC or network request.

The consumer selects the existing pdp_ip(mux-1) interface only from the validated
owned mux mapping. It reads the actual ifindex, AF_LINK identity and IFT_CELLULAR
kind. Actual IPv4 address plus contiguous supplied netmask, or actual IPv6
address plus prefix, populate original Manual schema properties. Missing
netmasks/prefixes stay errors rather than requesting inferred classful or default
configuration. Unusable gateway values remain errors; valid actual optional
routers are retained. Other-family and IPv6 link-local interface records are
preserved. A preexisting target-family address blocks initial configuration.
This is a conflict check, not a promise of exclusive external ownership.

Before the native add request, the actual current WDS generation/observation,
selected UIM, source age, interface identity, lifecycle ticket and live caller
authorization are rechecked. The service obtains an unguessable own UUID token,
uses MonitorPID, NoPublish, ClearState=false and EnableCLAT46=false, and calls
only the original add request on its retained bootstrap service port. The daemon
performs its original audit-token authorization. Permission/status/Mach and
serialization errors retain distinct domains. No root/entitlement bypass is
introduced.

A successful native add reply means addAccepted only. The returned ServiceID
must equal the requested own token. Kernel getifaddrs then separately observes
whether the actual address and mask/prefix exist on that same cellular ifindex.
addressObserved may remain false while the original daemon applies the request.
An explicit later observation can confirm it; a local callback, source receipt
or accepted service never becomes address/packet success. No routes or DNS state
are published by this component; NoPublish retains the native private-service
policy. Route/DNS/native data-service publication and traffic remain unfinished.

Removal uses only the retained original port, interface and own UUID. It never
uses an unexpected returned foreign token, wildcard interface or config-based
removal. Native successful removal, or known-existing own service now absent,
can release local ownership. A timed-out add followed only by no_such_service
cannot prove that delayed creation will never occur and remains quarantined.
Unexpected reply identity and ambiguous removal also retain bounded ownership.
Removal attempts revoke local address authority before IPC; they do not keep
reporting a valid address while native cleanup is unresolved. No automatic add
or replacement retries run. Native MonitorPID retains process-exit cleanup.

Actual WDS observer updates are coalesced before queue submission. Newer invalid
source revisions synchronously revoke the admission ticket and remain recorded,
so a delayed older valid snapshot cannot revive it. Equal later actual source
observations update evidence only; changed configuration removes the own service
instead of replacing it. A one-second timer withdraws services when the retained
actual source expires; cached snapshots do not renew source time. Controller
stop/reopen/destruction use the same revocation/removal path. Ambiguous cleanup
keeps its local slot and native lifetime in bounded quarantine. Physical network
stop, logical client release and native address-service removal remain distinct.

Focused/full source audits cover exact original IPC numbering/layout and add-only
semantics, future-only MIG build selection, actual WDS proof, manual schema,
interface/address observations, authorization/revision/error boundaries,
source withdrawal and all real controller lifecycle consumers. They keep the
old IMS server and complete carrier/emergency/configured-data/ownership gates
incomplete. There are29 own components,678 manifest paths, three old injection
rules and five patch files. No rule retires. All798 deleted uninstalled products
remain absent; source is uncompiled/unlinked and the service unactivated.

Only bounded source/primary-API/ABI, AST/JSON/TOML, manifest/reference, lexical
and whitespace inspection runs. No tests, MIG generation, compiler/linker/signing,
native target/service RPC, signature/hash checks, phone operation, installation
or boot runs. Finish all source migration and obsolete paths before building;
installation/boot still need later explicit authorization. Native DNS/route
publication, full data/emergency/call/media/SMS and coherent native service
ownership remain the full objective, not replaced by this address subset.
