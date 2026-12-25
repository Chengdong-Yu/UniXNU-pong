# Retire native code-page rewrites522

This round removes a different original-code modification path after runtime
injections reached zero: validated-file-page instruction rewriting. The former
AW initializer skip and MCM fixed persona-support result are deleted from
source selection. Their generic kernel hook, configuration and DT emitter are
also removed. No original instructions are moved into a new XNU policy stub.
The user's latest clearing priority supersedes the earlier recorded Sheng
exceptions; those old records remain historical, not active authorization to
reinstall the instruction changes.

The old hook accepted chosen/text-fixups and text-fixup boot arguments, parsed
filename/offset/before/after bytes, waited for a signed untainted file page and
then copied replacement instructions into it before executable mapping. Exact
byte and UUID qualification did not make that original code unmodified. The
selected patch adding the UBC parser/table, vm_fault callback and exported
prototype is deleted. The two-entry native table is deleted, along with its
manifest membership and selected patch-series entry. The ADT builder no longer
loads or emits any instruction payload. It constructs chosen from its own
declared properties; there is no passthrough of a previous chosen text table.

The AW initializer originally delegated to an empty preferences initializer.
Earlier source/device records identified a class-initialization ABBA with the
native Siri controller; the workaround skipped the initializer through a ret.
That bypass is now absent. No prewarm injector, new fixed return, daemon-image
replacement or kernel byte rewrite is introduced. The original AW/preferences
and Objective-C initialization path is restored. The earlier ordering risk
must be qualified in later actual boot/native diagnostics; removal alone does
not prove Siri/attention/microphone behavior or resolve that historical defect.

The MCM change forced personasAreSupported false. Original native code instead
consults the actual global configuration and persona policy. That original
decision now remains intact. Real native kernel personas, usermanagerd setup
and vnode-backed container leases with recipient credentials are preserved.
They allocate/validate actual native objects rather than editing the client's
return value. Complete native container/persona behavior still requires later
runtime qualification. No fabricated persona identifier or forced supported/
unsupported result is added to compensate for removing the code-page patch.

The remaining launchd binary customization was classified separately: it
changes its embedded __config plist resource, enabling the existing native
cache-loader and usermanagerd boot tasks in Restore. Those native task bodies
and success/crash policies are retained. This is resource eligibility, not
instruction replacement, consistent with the earlier permitted plist/resource
boundary. The source now requires a separate output from the original input,
bounds load commands and section counts, requires one exact resource section,
and rejects overlap with any other file-backed section. Exact native task
programs and typed RequireSuccess/AllowCrash values are checked before setting
the two PerformInRestore flags. Only that resource slice is rewritten, followed
by output signing at the future authorized build. Reports explicitly separate
resource changes from native instructions. No resource transform or signing
was executed now, and original input files remain untouched.

A recursive Python AST inventory also identifies byte-buffer/pack/write-byte
functions for the broader audit. Their source roles include plist/job resources,
own compiled kernel objects, source/ABI introspection, own ADT/boot/install
containers and native framework assets. Such a call is not automatically a
native instruction edit. The inventory is classification evidence, not a broad
proof that every system-modification path is retired. Selected kernel and
source audits positively check that the former instruction table/hook/DT/boot
payload route is absent and that the actual boot/persona/container interfaces
remain.

The separate legacy kernel activationFrame readiness/provision/accept flags,
remaining development AMFI/dyld policy, other kernel original-client models and
complete source/build/packaging stale-input audit are still required before
upstream merge and installation. Runtime injection rules and dynamic userland
patch-site files remain zero. Full native hardware/cellular/media functionality
and independent-service ownership are incomplete; unavailable behavior and real
errors are not replaced by false positive models to make the clean boot pass.

Inventory is31 components,68 recursive code files and702 manifest paths with
none missing. The two old file-page payload entries and their selected generic
rewrite engine are retired in this round. No installed/shared-cache bytes were
read back, edited or re-signed. All798 deleted uninstalled products remain
absent and no current migration build candidate exists.

Only bounded source/ABI, AST/JSON/TOML, patch/reference/lexical and whitespace
inspection ran. Source is uncompiled/unlinked/unactivated and runtime unqualified.
No tests, MIG, compiler, linker, signing, original iOS function, native/modem
request, phone operation, installation or boot ran. Finish the remaining genuine
boot/interface rewrite and obsolete-path audit, FIRST merge UniXNU upstream
while preserving dirty sources, then build matched inputs and perform one clean
whole-system installation, erase Data and boot as explicitly authorized. Use
the newly created actual Data UUID consistently. No intermediate partial build
or boot is authorized by that sequence.
