# services525: native mount view for unchanged Cryptex aliases

Original22G100 OS contains native aliases into `/System/Cryptexes/OS`, leading to
`/private/preboot/Cryptexes/OS`. The original Preboot mount point is empty. The
read-only SystemOS root union provides ordinary paths but cannot alone supply
these explicit canonical paths. Rewriting Apple's aliases is retired.

Following UniXNU's `zzyb-native-cryptex-os-view.patch` mount structure, the selected
XNU source now creates only owned Data directories under
`/private/var/pong/boot-namespace`. It exposes their Preboot tree as a read-only
union at the existing native `/private/preboot` mount point, then binds actual
read-only SystemOS `/System` and `/usr` into the two canonical children without
union lookup. No Apple file, cache, preference, executable or symlink is written.
The adjacent upstream cache-deletion helpers are deliberately excluded.

Before creating this view, actual UUID-bound root/SystemOS/Data mount admission
must have succeeded. Each owned directory is checked without following the leaf,
on the actual Data mount, with root:wheel ownership and no group/other write.
The original Preboot target must be a read-only APFS directory on the admitted
original OS device. Both source directories must belong to the actual read-only
SystemOS root mount. Each bind checks its returned read-only/union/source/type
relationship; failure rolls back its own mounts in reverse order and records the
real error/stage. There is no invented successful view on failure.

The native bindfs boot authorization is confined to the pre-userspace kernel
scope and actual PID1. Original entitlement checks remain for ordinary callers.
The old `BINDM_FORCE_ROOT` substitution is removed: genuine file ownership and
modes remain authoritative. Native bindfs mount identity remains native.

The source patch was replayed against the selected original11417.140.69 files,
after every selected prior patch, in an isolated temporary source directory.
This is source application/inspection, not compilation or target execution.
Runtime behavior remains unqualified. No original Data cache is deleted.

This supplies the OS Cryptex view only. AppOS/ExclaveOS and unavailable hardware
are not fabricated. Own cellular sources remain unactivated; IMS adaptation is
paused. Final native boot/AMFI/obsolete-path audit and the separately authorized
upstream integration, matching clean install/Data recreation/build and boot are
still pending. No device operation or intermediate build occurred here.
