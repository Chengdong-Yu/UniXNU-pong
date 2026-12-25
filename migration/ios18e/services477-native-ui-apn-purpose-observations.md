# Native UI APN purpose observations477

The independent carrier input pipeline now observes each actual UI APN's
original purpose mask and derives additional UI-list availability results
where the inspected native policy proves them. These observations extend
the existing slot-scoped Attach APN composition and GSMA default-input
predicate. They do not supply missing carrier policy or select a modem APN.

The existing UniXNU/Sheng trees contain no implementation of the selected
UI APN preference/editability policy. Inspection of the original22G100
UI_APN_StorageImpl and its entry parser establishes the following semantics:
the parser reads type-mask as unsigned32, then the apply path either bypasses
carrier editability for an actual string source unequal to usersettings,
or requires the actual carrier editing gate and masks. A later wireless-modem
predicate may clear only the0x08000030 group. The original retained list
discards entries whose resulting purpose is zero; availability is nonempty
retained list or nonnull typed Attach APN.

The own bounded implementation retains one raw mask and optional list
membership per entry. A missing mask is the original zero input. A zero
mask cannot survive any subsequent filter and is known discarded. An
actual non-usersettings source bypasses the carrier editing masks; any
requested bit outside the wireless-modem group then proves list membership
regardless of that group's still-unknown validation outcome. All other
nonzero cases retain unknown membership until their genuine policy inputs
exist. No purpose names, carrier decisions or allowed APN set are guessed.
The source field affects this list predicate only; it supplies no caller
authorization, entitlement, trust or configuration signature.

The original exported ctu::cf::assign unsigned32 conversion is reused through
its reviewed native ABI with exact OS-build/module/export provenance checks.
Numeric conversion failure or a malformed typed object returns an error,
never a fabricated zero or evidence of absent APNs. The implementation does
not duplicate unconfirmed negative, floating-point or overflow behavior.
The original function is only referenced in source; no target function was
executed on the host or device during this migration work.

Actual Attach APN presence, including an empty dictionary, or any proven
retained entry gives known UI availability. Without Attach APN, all entries
proven discarded gives known absence, including a nonempty array of zero
purpose requests. Without either proof the result stays unknown. The prior
explicit user-switch and actual mobile MMS precedence remains unchanged.
Only known UI absence and actual null/empty MMS permit the GSMA default
inputs; this still does not prove parent eligibility or signed GSMA layer
application, activation, native call capabilities or modem success.

The new observations have the existing4096-entry and immutable configuration
bounds. Final admission rederives the source branch and every raw-mask/
membership observation from the retained exact composition. It checks vector
bounds before copying and preserves the actual oldest preference receipt,
current UIM generation/channel, resources, signature and queue-age gates.
No APN, credentials, subscriber fields or source values are logged or exposed
over native IPC. The independent service remains unactivated.

Actual carrier AllowEDGEEditing, the new and legacy editability masks,
wireless-modem policy, complete APN validation and WDS consumers remain
unfinished, along with the full carrier/call/SMS/data/native-ownership and
hardware migration. Three old injection rules/eight patch-site files remain;
none is retired by this partial carrier input work. The separate legacy
kernel BSP activation compatibility path stays in the final handoff audit.

Source/ABI, Python AST, JSON/TOML, manifest/retirement/selection and whitespace
inspection only. Current source is uncompiled/unlinked; no native function,
signature check, compiler, linker, signing, test, hash, device operation,
installation or boot runs. All798 deleted uninstalled products remain
absent, with no current candidate. Finish the full migration and obsolete-path
audit before building; installation/boot remain held for later authorization.
