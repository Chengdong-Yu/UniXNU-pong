# Retire IMS process injection519

This round implements the user's latest priority: remove old original-process
modifications, rewrite their boot-required behavior through genuine interfaces
and audit all obsolete paths before upstream merge and clean installation.
The remaining libpong-ims18 source/build/bootstrap/package path is now retired.
This removes the source of thirteen static attach expressions and seven callback
rows. Full native cellular functionality and the overall migration are still
incomplete. No build, installed-file change, native request or boot occurred.

The removed constructor ran only inside original22G100 CommCenter and registered
three image observers. Its work replaced registration-map queries/events,
NR/LTE/generic availability, driver selection, IMS Dial/End/EndAll delegation,
VOICE parser/formatter decisions, callback identity/state conversion and the
flash-info capability path. It also made original code pages writable and
installed trampolines. None of those actions is PID1 initialization, modem
firmware/PAS startup, RFS preparation or a required filesystem mount. There is
therefore no boot-required operation from this library to reproduce elsewhere.
The original consumers now follow their own code and genuine results; missing
cellular functionality is not filled with a new patch or synthetic success.

The server source and its exclusively used slot-registry helper are deleted.
The CommCenter bootstrap entry is removed. native_services18 no longer builds
an injected dylib; it retains only the own system-app registration consumer.
The preparer no longer selects/stages the IMS library. Its name is explicitly
retired for future runtime intake and mounted-system cleanup, so a stale build
directory cannot reinstall it through the REC updater. The updater rejects
retired runtime names before device/filesystem access. No updater or mounted
cleanup was executed now. Old installed402 evidence remains historical and
does not imply that this source retirement has already reached the phone.

The kernel-side orphan was traced separately. PongModemIms allocated two
dedicated QRTR control points, bound/subscribed/polled IMS/IMSA, optionally sent
the pong_ims enable request and copied results into custom PongIMS registry
properties. The removed process hooks were those properties' only code
consumers. The dedicated observer/control source, runtime dispatch/poll/report,
publisher declaration and implementation are retired together. This removes
an orphaned settings writer as well as a display-model side channel. It does
not move the original-process patches into XNU or substitute another registry
success model.

Actual native QMUX/QRTR request/reply ownership, PAS/firmware/RFS startup,
UIM/SIM, NAS and real PDP/WAN handling remain. Internal VOICE observation used
by kernel audio lifecycle and the separate real DCM transport remain. Their
state/completions are not claimed equivalent to working call media. The own
independent service sources continue to use actual IMS18/IMSA33 clients and
original native query/notification interfaces. They remain uncompiled and
unactivated; no new main, Mach-port handoff or competing QMUX owner is selected.
Full calling/SMS/carrier/media/identity/data functionality and service ownership
stay tracked as unfinished rather than being prerequisites for retaining an
obsolete patch after the user's explicit purge priority.

Local UniXNU QcomBaseband component metadata, README and native bridge source
were consulted. The preserved boundary is the real AppleBaseband/IOABP/QMUX
provider and actual board firmware/transport ownership. The deleted registry
poll and client trampolines have no boot responsibility in that boundary.
Pong remains SM8475/X65; no SC7180 or Sheng SM8550 constants are transplanted.
Legacy activationFrame and the remaining BBU/context/RFS/icon paths require
their own subsequent retirement/native-contract review. Two explicitly
documented Sheng page corrections remain visible exceptions for later audit.

The focused retirement audit checks the deleted sources/symbols, complete
runtime-name rejection/cleanup, builder/preparer/bootstrap, native-source
manifest, kernel publisher/QRTR control removal and preserved native transports.
The full recursive source audit retains independent service/card/call/WMS/WDS/
SMSC/authority/cleanup checks. Its prior assertions that the old server must
remain selected are replaced by positive source-retirement assertions. Earlier
ABI evidence and installed build records remain historical; no audit fabricates
a completed native service or hardware result from removal alone.

Current source has two bootstrap injection rules and four patch-site files:
the remaining Preferences icon path and CommCenter BBU/context/RFS path. The
own cellular components contain no process-injection sites. Inventory is31
components,72 recursive code files and707 manifest paths with none missing.
IMS server attach expressions/callback patch rows are now absent from active
source; the earlier13/seven inventory is retained privately as removal evidence.
One old injection rule is retired in this round. All798 previously deleted
uninstalled products remain absent and no current build candidate exists.

Only source/ABI, AST/JSON/TOML, lexical, reference and whitespace review ran.
Source remains uncompiled/unlinked/unactivated and runtime unqualified. No C++
semantic/native-client/hardware validation is claimed. No tests, MIG, compiler,
linker, signing, original iOS function, native/modem request, phone operation,
installation or boot ran. Next priorities are the remaining old injection/
original-userspace modification paths and genuine boot-required rewrites.
After that audit, FIRST merge UniXNU upstream while preserving dirty sources;
then build matching inputs, perform one clean installation, erase Data and boot
as explicitly authorized. Select the new actual Data UUID consistently. No
intermediate partial-migration build or boot is authorized by this sequence.
