# Native session-owned IP state publication495

This round continues only libpong-ims18.dylib. NativeIpConfiguration now has an
explicit private controller consumer for publishing validated owned WDS address
and DNS inputs to the original IPMonitor service-state schema. It does not
activate a service, patch CommCenter, or retire the remaining IMS server adapter.
The current source is uncompiled and unlinked.

Publication requires the actual confirmed owned WDS allocation, Start handle and
profile, latest observation, current selected UIM application, live caller grant
and controller lifecycle ticket. The original add-only IPConfiguration address
service must already be accepted and its exact manual address/mask or prefix
must actually exist on the same cellular ifindex. The original private
Plugin:IPConfigurationService:<own UUID> output is read, bounded, deep-frozen and
checked against that request. Only family-specific Addresses, SubnetMasks or
PrefixLength, Router and InterfaceName are projected. Two equal original private
observations bracket publication; the actual kernel address is checked again.

The original SystemConfiguration APIs are resolved from their genuine image,
including actual UseSessionKeys. Only State:/Network/Service/<own UUID>/IPv4 or
IPv6 and its optional DNS key are written. DNS ServerAddresses contain actual
same-family WDS addresses, deduplicated without inventing a resolver. Unsupported
IPv6 link-local scope is an error. No State:/Network/Global, Setup, rank,
ConfirmedServiceID, preference, direct route or direct interface writer is used.
Original configd authorization remains effective.

First-party configd-1351.140.5 confirms that session-owned writes reject existing
foreign keys and session close removes a key only while it still belongs to
that session. A later external update can detach ownership and must survive.
SetMultiple cannot establish per-key success because its server helper ignores
individual failures. Each actual SetValue result and a coherent CopyMultiple
readback are therefore required. Partial failure closes the own session instead
of explicitly deleting keys. Publication flags distinguish accepted state,
matching state readback and DNS input publication; they do not establish an
installed route, selected resolver, packet delivery or native emergency context.

Source review caught that installing a disconnect callback alone does not create
native death notifications. The publishing session now registers its native
dispatch notification source. Cleanup cancels that registration before dropping
our store reference; queued native callbacks retain their own store/context.
The watch itself uses atomic retain/release, with nothrow allocation. Read-only
short-lived sessions are not scheduled. A process-wide32-context admission bound
is held until the last actual native/context callback reference is released;
queued native cancellation cannot create unlimited retired registrations. The timer checks live retained authority,
nonwrapping admission ticket, actual source age, actual kernel address and exact
published values. It withdraws publication if any of those are lost, on DNS
changes or on native disconnect. Actual address observation updates observedAt
only; it never renews source receivedAt. Explicit address observation also
withdraws publication when that address disappears.

Closing a native session is asynchronous. Releasing it is not proof that the
server has removed its keys: a separate actual multi-key absence observation is
required. Pending cleanup retains the bounded owner and native lifetime; foreign
or ambiguous remaining state is never explicitly removed. Native own-ID address
removal is attempted even when publication cleanup is pending, and both proofs
are required before the owner slot is released. Original eight mux/family owner
slots and sixteen prequeue callbacks/controller consumer leases remain.

Important limits remain. The original SystemConfiguration client can internally
reconnect and retry calls, including within SetValue; a disconnect callback is
not a prewrite authorization fence. Notification registration and library IPC
also have original internal waits/retries. This source does not claim bounded
native IPC, retry-free writes, uninterrupted native session identity or complete
route/resolver observation. Exact22G100 binary behavior and runtime have not been
newly qualified while the existing authorized read-only mount dialog is pending.
Original module/build guards and first-party source do not substitute for that
qualification. These are explicit remaining integration conditions, not reasons
to move original-library patches into the kernel.

The controller routes explicit operation0 apply,1 observe and2 publish through
its existing actual network refresh/current UIM and retained live authorization.
There is no new native wire selector, main, job, selected Mach endpoint or QMUX
ownership handoff. Original six-field capability consumers cannot infer a
configured emergency context or complete data availability from this subset.
Full carrier policy, emergency APN/context, call/media/SMS, route/resolver output
observation and coherent independent service ownership remain incomplete.

The focused IMS item audit and full source/reference audit cover these actual
paths and the remaining old server. The expected inventory is29 own components,
679 manifest paths, three old injection rules and five patch-bearing files. IMS
still contains one server patch file,13 static attach expressions and seven
callback rows; there are zero client replacement targets. No old rule retires.
All798 previously deleted uninstalled build products remain absent.

Only bounded source/API reads, AST/JSON/TOML/reference, lexical delimiter and
whitespace inspection ran. No test, MIG generation, compiler, linker, signing,
native target function, service IPC, image/hash check, phone operation,
installation or boot ran. Finish all migration and obsolete-path audit before
building. Installation and boot still require later explicit authorization.

Primary API and daemon facts were read from Apple configd-1351.140.5:

- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/SystemConfiguration.fproj/SCDOpen.c
- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/SystemConfiguration.fproj/SCDNotifierInformViaCallback.c
- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/configd.tproj/_configset.c
- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/configd.tproj/_configclose.c
- https://github.com/apple-oss-distributions/configd/blob/configd-1351.140.5/Plugins/IPMonitor/ip_plugin.c

No original implementation or generated Apple ABI dump is published here.
