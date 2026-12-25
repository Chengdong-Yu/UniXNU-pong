# GSMA region routing and IMS injection audit478

The current migration item is libpong-ims18: its client capability hooks and
CommCenter call-controller modifications must be replaced at genuine native
service interfaces. This round stays within that item. A count of one runtime
library does not describe the number of functions it modifies.

The independent carrier component now implements the original GSMA MCC range
route. It consumes the actual same-card UIM identity and a decoded immutable
mccRangeLookUp.plist dictionary, validates card/channel/source freshness, and
keeps the first inclusive StartMCC/EndMCC match in original array order. Without
a matching row it retains the original DefaultFile route. MCC comes from the
actual EF_AD-qualified home observation checked against the same IMSI.

Missing range bounds use the original initialized zero input. Malformed typed
objects or failed numeric conversions return errors. The original signed32
ctu::cf::assign export is referenced through its reviewed native ABI, with
exact22G100/module/export provenance. Its function is not executed during this
source work. The selected resource leaf is bounded, typed UTF8 and contained;
no caller-supplied filesystem root or guessed subscriber/country is added.
The result preserves the original UIM receipt, slot and generations and
validates that source again before return. It never renews source age.

This codec returns the next resource filename only. It does not read or admit
that file, verify a signature, choose the final configuration, merge a GSMA
overlay or publish native capability. The resource owner must still pin the
actual map and selected files and apply the real OtherKnown selection/trust
and parent policy before use. There is no new main, job or endpoint selection.

Original resource inspection confirms that a declared DefaultFile can be
absent. A filename from this route is therefore never evidence of a readable
configuration. Original GSMA processing separately selects the regional
SIM-qualified mapping key and then a typed OverrideConfiguration; those
remaining operations must preserve actual resource, card and trust evidence.
Generated Apple ABI/resource dumps stay private.

The focused source audit separates the remaining work as follows:

| Existing modification in this item | Genuine replacement and remaining deletion condition |
| --- | --- |
| CoreTelephony sync/async call-capability result mutation | Own original native getCallCapabilities selector and complete six-field source; its producer is still missing. |
| CSD capability callback, delegate/getter hooks and polling | Original native callCapabilitiesChanged notification from the same complete source; existing VoLTE configuration notifications are a separate interface. |
| Four TUCallCapabilities class-method replacements | Original TU/native capability consumption and real support/enabled/availability contracts; ownership of a kernel provider alone is not support evidence. |
| CommCenter registration/radio-map mutation and driver/Dial/End delegation | Own actual IMS/NAS/VOICE producers, native requests and full operation policy; current partial interfaces remain unactivated. |
| IP-voice parser/predicate edits, callback identity rewriting and flash-timer override | Own bounded QMI codec and real call lifetimes/native events, with complete source, carrier and media behavior; no original object/page writes. |
| Bootstrap, adapter build and runtime packaging | Coherent exclusive modem/native-port ownership, own main/job/credentials, then removal of all old sources/build/rule/package paths and installed-file retirement. |

The audit records actual active references in bootstrap18.c, native_services18.py
and prepare-ios18e.py, the source manifest, and the updater's explicit runtime
intake/retirement boundary. The old library is not yet retired. Its four
patch-bearing files and read-only slot helper are tracked separately. Source
hook expressions, loop-driven targets and the bootstrap rule are not counted
as interchangeable units. Full calling/identity/carrier/SMS/data/service
ownership and relevant hardware obligations remain in the complete goal.

The latest user preference to concentrate each round on one injection item
is recorded in AGENTS.md and the migration matrix. Partial source work does
not satisfy the item's retirement gate. Other remaining items stay recorded
in the full inventory. No old rule is removed in this round.

Only source/ABI, Python AST, JSON/TOML, manifest/reference/retirement and
whitespace inspection runs. There are25 independent components,655 manifest
paths and three old injection rules/eight patch-site files. The current
source remains uncompiled/unlinked and unactivated. All798 deleted uninstalled
products remain absent; there is no current candidate. No test, native target
function, signature/hash check, compiler/linker/signing, device operation,
installation or boot runs. Finish all migration and obsolete-path audit before
building; installation/boot still require later explicit authorization.
