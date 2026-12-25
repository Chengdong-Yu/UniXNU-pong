# Native MVNO carrier layer457

The owned ordinary carrier resource pipeline now selects and composes its MVNO
layer after the actual device stage. It uses the same coherent UIM identity
observation as directory-alias scoring. The result retains selected resource
pattern/configuration and provenance separately from the admitted base and
device values. Other native layers, lifecycle and actual native consumers remain
unfinished; no final carrier/call-capability claim is made.

Original CommCenter inspection establishes this order: device overlay, then the
distinct MVNO overlay. The MVNO context reads MVNOOverrides from the current
dictionary. Each valid group supplies a SupportedSIMs array and an
OverrideConfiguration dictionary. The original producer filters each string
pattern through that pattern's SupportedSIMOverrides device rule from the
bundle's supported_devices.plist. This particular scope does not substitute
the root-level device defaults for an absent per-pattern rule. Malformed group
values and non-string elements are skipped by the original producer. Repeated
exact pattern keys use CFDictionarySetValue, so the last enumerated valid group
supplies their configuration.

The own implementation preserves that CoreFoundation enumeration, filtering
and dictionary behavior. It shares the reviewed device-rule predicate with the
ordinary resource path while keeping the two scopes explicit. The original
ordinary MVNO route then uses the same IMSI/GID/ICCID scorer as directory aliases
and the general highest-positive-score lane; strict improvement preserves the
first candidate at equal scores. It does not use metadata version comparison
between these pattern entries. The selected OverrideConfiguration is applied
to the current base/device value with the original exclusion-aware merge.
No original executable offsets, method replacements or native object-layout
clones are used by the source.

SupportedSIMs patterns are native plist strings, so their own32KiB extent is
separate from the255-byte filesystem leaf limit. Both routes share the same
scoring operations, actual input validation,8192-entry/1MiB aggregate inventory
bounds and real45-second card/application/channel age checks. This avoids a
second implementation of match weights, qualifier order or floating-point
operations. The device-rule reader also shares one predicate rather than
duplicating prefix/exact hardware comparison semantics.

The optional supported_devices.plist is observed against the chosen bundle tree
before the original signature call. A new after-call read must preserve exact
bytes and file identity, or preserve actual absence. Regular-file, EOF and
within-bundle link checks apply. Its bytes count toward the existing4MiB
base/device/policy input limit. Decoding preserves native property-list errors;
the immutable policy file and its actual receipt remain in the result. Resource
and policy-file observations are checked again before completion.

MVNOOverrides groups are bounded to4096; accepted unique patterns to8192. The
existing32-depth,262144-work-unit and16MiB scalar-content budget applies to this
layer's input validation, iteration and composition. A matched result retains
the actual positive score, resource pattern and immutable selected/composed
dictionaries. NoOverrides, NoMatchingSIM and MatchedSIM are explicit states.
Missing metadata is not converted into a positive carrier model, and failed,
oversized, malformed top-level or stale inputs remain errors. No-match states
leave selected/composed values nil.

The resource owner now obtains one actual UIM identity read and calls the shared
scorer directly on its own bounded worker. The obsolete separate asynchronous
alias-reader API, task counter and extra worker queue are removed. The existing
resource owner retains at most16 tasks until their actual completion. Private
identifiers remain transient worker input and are excluded from the returned
resource/score records, native IPC, logs and persistence. Final authoritative
UIM slot/card/channel checks still gate publication. No second SIM read is
inserted after signature admission, and later work cannot renew the actual
signature receipt or source time.

The earlier device NoMatchingFile state still records input absence. The
original higher-level caller retains its current base file when there is no
device payload and proceeds to MVNO matching; the own MVNO stage uses that base
for its lookup while keeping the absence state. It does not publish a completed
base-only fallback. Native multimode/GSMA/global/country/default/activation
routes, generated-overlay trust/cache/lifecycle, emergency APN, subscriber
personalities, six-field call capabilities and complete native consumers remain
required, along with the other calling/SMS/data/service-ownership/hardware/media
migrations and obsolete-path retirement.

This stage adds no native wire, endpoint, job, notification, value log, persistent
cache, filesystem/SIM write or original-process modification. Current source is
uncompiled and unlinked. Only bounded source/ABI, Python AST, JSON/TOML,
selection/retirement and whitespace inspection run. No target function,
signature verification, image hash, test, compiler, linker, signing, device
operation, installation or boot is executed. Component count remains23, three
old injection rules/eight patch-site files remain, and all798 deleted uninstalled
build files stay absent. Finish the full source migration and obsolete-path
audit before building; retain the installation/boot hold for later explicit
user authorization.
