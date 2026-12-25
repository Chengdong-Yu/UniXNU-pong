# Coherent native carrier and GSMA inputs484

This round continues the libpong-ims18 injection item. The new read-only
readNativePhoneCarrierGsmaInputs entry point combines ordinary carrier,
wallet/UI-APN/mobile-MMS admission and conditional OtherKnown GSMA resources
inside one bounded worker. Both resource branches receive the exact same
transient UimCarrierIdentity and pinned System/User root handles and inventory.
Two independent API results with equal card generations are not joined.

The worker retains NotRequested, Disabled and DefaultPolicyRequired outcomes
without opening a named GSMA resource. Only an actual explicit enabled wallet
switch or proven default UI/MMS inputs reaches the shared named-resource reader.
QualifiedResource means a signed, observed resource input; its NoMatchingSIM
outcome is still separate from a selected OverrideConfiguration. The original
parent eligibility and final layer application are not inferred from this state.

The standalone named route and this combined route now use one private reader
for the original name filter, per-store uniqueness, constant50 ranking, actual
MCC/region/SIM selection and genuine type2 signature admission. The ordinary
route retains its own SIM scores, base/device/MVNO/Multimode stages and scoped
wallet/UI/MMS inputs. Named-only reads do not accidentally request ordinary
levels because of the enum ordering. Both helper-dependent routes require an
explicit reviewed MMS/MMS2 key before admission and use the actual double
mobile-helper read. Physical QMI slot never chooses that key.

After the named read, every consumed ordinary and named file is reopened and
compared with its retained complete bytes and file identity. This covers base,
device overrides, optional MVNO device policy, GSMA range, region and optional
payload. Each side preserves its 1MiB/file and 4MiB aggregate bound; rechecks
are bounded to MaximumOverrides+3 files. Each branch keeps the existing parser,
tree, task and memory budgets. The combined result contains at most one
immutable nested named resource; nested combined inputs are rejected.

Current-input checks rederive wallet/UI/MMS admission and native slot, verify
state/resource presence consistency, same UIM source receipt/physical slot/
card/channel and equal root paths/origins/identities. Nested resource signature,
file provenance and age are checked again at final publication. Existing
45-second source/card and one-second signature, preference and final-queue
limits remain. Rechecking file bytes or observing a later card never renews
an earlier source receipt. Final UIM publication still requires sameApplication.

Native parent investigation confirms that a separate branch reads 1xIMSI
before one conditional GSMA skip; other branches enter the GSMA stage directly.
The nearby HomeBundleIdentifier and OtherKnown.bundle keys were also resolved.
The original bundle-type table identifies value1 as kCarrier, not a SIM type.
The same parent's other keys resolve to CarrierID, IMSI and ICCID through their
original initializer. Actual activation-derived CarrierID and 1x/GW input
construction therefore remain separate from observed UIM identity. No
unconditional parent permission, final GSMA merge or complete carrier capability
is inferred. Those conditions and full global/default/country/activation/
personality, emergency APN/configured data and native six-field/TU consumers
remain requirements of this same IMS item.

Focused review and full source audit cover the common reader's two actual
callers, same-identity/root ownership, disabled/unknown branches, exact file
rechecks, bounded nesting, final freshness and all old item source/build/
bootstrap/package/runtime references. There are26 own components,663 manifest
paths and three old injection rules/eight patch-site files. No old rule retires;
libpong-ims18 remains selected until its complete genuine replacement and
coherent service ownership handoff exist. New source has no injection sites,
native IPC exposure, job, port takeover or activation.

Current source is uncompiled/unlinked and unactivated. All798 deleted
uninstalled products remain absent; there is no migration build candidate.
Only bounded source/ABI, AST/JSON/TOML, manifest/reference and whitespace reads
run. No tests, compiler/linker/signing, native target/signature/hash execution,
device operation, installation or boot runs. Finish all source migration and
obsolete-path audit before building; installation/boot still require later
explicit authorization.
