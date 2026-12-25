# Native fixed configd session496

This round continues the same libpong-ims18.dylib item. It replaces the495
SystemConfiguration library wrapper with an owned narrow client of the original
configd protocol. It does not patch the original library or any native process.
The session-owned address/DNS state consumer remains internal, uncompiled,
unlinked and unactivated.
No old injection rule retires; full IMS/call/data/service ownership is incomplete.

Source review confirmed that the original SCDynamicStore layer reconnects and
retries requests internally, including SetValue. Its outer authorization check
cannot run before that hidden retry. This path has been removed from current
source: no dynamic SystemConfiguration resolver, SCDynamicStore call, disconnect
callback, native notification registration or retained callback context remains.
Fixed Mach session ownership replaces that machinery, using the same genuine
configd service and original server-side authorization.

Own client-only MIG declarations preserve actual configd-1351.140.5 subsystem
20000: open20000, copy20010, set20011 and copy-many20016. Every other operation is
skipped, including remove, batch-write and notifications. The open request retains
its original server audit trailer and returned move-send session port. Original
special reply-port behavior is retained. Five-second send and receive timeouts
are declared; the future recipe generates and compiles only this client after
all migration source/audit is complete. No MIG generation, compiler or generated
client execution occurred. This is protocol/API fact reimplementation, without
copying Apple implementation, a private original struct or guessed message layout.

Opening uses the original privileged bootstrap lookup for
com.apple.SystemConfiguration.configd with the reviewed launchd flag/signature.
There is no caller-selected endpoint, SCD_SERVER environment override, unprivileged
fallback or lookup retry. The actual selected OS build is checked. A returned
session send right is retained until close/error; no operation reconnects it or
silently retries a write. Each write serializes inputs first, checks actual
current WDS/UIM/source age, lifecycle ticket and live caller grant, then submits
one original RPC on that retained session. Original configd captures credentials
from the native audit token and still runs checkWriteAccess/checkReadAccess.

The original wire encoding is preserved: UTF8 external-representation names/keys,
binary property lists for options/values, out-of-line returned serialized values.
Copy-many returns an outer property-list dictionary containing serialized DATA
values, requiring a second bounded decode. Both layers are decoded correctly;
DATA is not mistaken for an address model. Response bytes have a64KiB admission
limit before property parsing; decoded values keep the existing depth8/nodes256/
string and collection bounds. Reply VM allocations are owned through all exits
and deallocated. Parsed NSData copies bytes before that mapping is released, so
an autoreleased object cannot retain a borrowed unmapped pointer.

Native copy-many can silently remove keys denied by read policy. Missing entries
therefore trigger actual per-key reads on the same retained session. Only original
kSCStatusNoKey1004 establishes absence; protected, changed, present, malformed or
transport-error results remain errors. Existing two-key coherent values must
still equal publication. Cleanup never sends remove-key or overwrites foreign
state. Dropping only the own session send right triggers original NO_SENDERS
cleanup, where configd removes only keys still owned by that session. An external
update that detaches ownership remains preserved.

A transport failure closes the local session and is never retried. Open and
write errors retain actual Mach status separately from configd status. A failed
open/write may still have been queued in the original server, so its process
admission slot stays quarantined. At most32 admitted/unknown session operations
can remain process-wide. Active publication also retains its existing one of
eight mux/family owners and native lifetime. A timed-out write cannot be declared
withdrawn merely because another session observes absent keys: that would not
fence an older queued write. Such publication remains quarantined. Known completed
writes still require separate actual post-close absence evidence before releasing
the mux/family owner. Pending/foreign state never becomes false cleanup success.

The original one-second source timer now reads the fixed session directly. A
session/transport failure withdraws publication and no library reconnect occurs.
Actual source/authority/address changes and original IPConfiguration private
output checks remain. Constructor paths perform no native service lookup or RPC.
Current publication flags mean accepted original state and exact readback only;
no installed route, selected resolver, traffic, complete native configured context
or six-field emergency/call result follows from them.

Limits remain explicit. A five-second send and receive setting is not one total
five-second operation deadline. The privileged bootstrap lookup has its own
native behavior. Authorization is checked immediately before one client request;
revocation cannot atomically cancel a request already queued/executing in another
process. Unknown completion therefore stays quarantined, with original session
cleanup still asynchronous. Exact22G100 binary protocol/runtime and future MIG
output have not been newly qualified while the existing authorized read-only
mount dialog remains pending. Actual route/resolver output, full policy and
coherent main/jobs/credentials/native ports/exclusive QMUX handoff remain pending.

Focused/full audits derive own request IDs from the selected first-party .defs,
check original serializer layers, server audit/access and no-senders cleanup,
verify current controller/consumer paths, timeout/error/ownership/absence gates,
and search obsolete wrapper/build/bootstrap/package/runtime references. Current
inventory is29 components,682 manifest paths, three old rules and five patch-bearing
files. IMS still has one server file with13 static attach expressions, seven
callback rows and zero client replacement targets. The historical495 API route
is superseded in source; the actual old IMS runtime remains selected until the
complete genuine replacement and ownership handoff exist. All798 deleted
uninstalled products remain absent.

Only source/API, AST/JSON/TOML, lexical, reference and whitespace inspection ran.
No tests, MIG generation, compiler/linker/signing, original native target/service
call, image/signature/hash verification, phone operation, install or boot ran.
Finish full migration and obsolete-path audit before build. Installation/boot
still require later explicit authorization.

First-party facts:

- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/SystemConfiguration.fproj/config.defs
- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/SystemConfiguration.fproj/SCDPrivate.c
- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/configd.tproj/_configopen.c
- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/configd.tproj/_configget.c
- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/configd.tproj/_configset.c
- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/configd.tproj/configd_server.c
- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/configd.tproj/session.c
- https://github.com/apple-oss-distributions/launchd/blob/main/liblaunch/bootstrap_priv.h

Private original source/ABI evidence stays outside the public source manifest.
