# Native device carrier overlays454

The owned carrier resource producer now reads the original device overlay
sequence for the actual chosen ordinary SIM bundle. It retains the admitted
base configuration separately and returns the immutable device overlay merge
with exact file, hardware and receipt provenance. This is source work for the
independent service; its main, jobs, Mach ports and QMUX handoff remain unselected.

The selected original CommCenter calls compatibleHardwareConfigurationString,
passes that actual value and the ordinary plist extension to CarrierBundleUtilities
findMatchingFile, then merges the returned sequence. Inspection establishes a
native vector of native strings as the return ABI; its return type cannot be
deduced from the export name alone. The owned reader calls that original export
after exact build/module/export and native container ABI checks. It preserves
the returned order rather than recreating filename specificity. It never
substitutes the D94 ABI donor for the actual device configuration.

The inspected resources contain ordinary overrides plist payloads alongside
DER/PRI material. The original generic dictionary reader uses the native
property-list decoder for the plist payloads. No DER schema, entitlement decoder
or opaque native shared-reference ABI is guessed. The original merge helper's
CoreFoundation imports establish recursive merging only when both values are
dictionaries; otherwise the incoming value replaces the prior value, including
arrays and scalars. The own merge uses those CoreFoundation operations directly,
without calling the helper through an invented return layout.

Every selected name must be a unique bounded overrides plist leaf inside the
retained chosen bundle. Up to64 files are admitted, each at most1MiB, with base
and overlay input bytes together at most4MiB. Reads use the same complete
EOF/identity/link-containment contract as the base. The first bytes must match
the surrounding tree record and be identical to a new read after the original
bundle-signature call and tree comparison. Actual hardware and the complete
ordered native matcher result are rechecked. Empty native matching is ENODATA:
the original API also uses an empty vector for directory failure, so this source
does not turn that ambiguity into a successful base-only device configuration.

Exact immutable plist dictionaries are decoded with actual CFError propagation.
No unreadable or malformed selected file is skipped. Recursive validation/merge
shares a32-depth,262144-work-unit and16MiB scalar-content budget across the
sequence and final dictionary; these are processing limits, not claims about
all allocations inside the native parser. The final merged device dictionary
is deep-copied with immutable options. Each exact file byte/dictionary object
and its first receipt remain in the result. The existing base parser now shares
the same immutable dictionary decoder instead of retaining duplicate code.

The device result's oldest receipt includes the required base observation.
Current candidate, hardware, file identities, authoritative UIM slot/card/channel
and45-second source age are rechecked. The original signature receipt must still
be less than one second old at final completion; later parsing and checks do
not renew it. No partial failed result is published. These bounded observations
do not create an atomic filesystem or establish the separate native DER/PRI
trust/configuration routes from a bundle-signature result alone.

Only the device sequence is merged here. Its ordering relative to MVNO,
multimode, GSMA, global, country/default/activation and other native layers, and
their complete trust/applicability/lifecycle, remain required. The base and
device dictionaries are not yet the final carrier policy, emergency APN,
subscriber personality or six-field call-capability model. No native wire,
notification, value log, persistent cache, filesystem/SIM mutation or original
process modification is introduced.

The source remains uncompiled and unlinked under the user's source-first
instruction. Only bounded source/ABI reads, Python AST, JSON/TOML, source
selection/retirement and whitespace inspection run. No target function,
signature verification, hash, test, compiler, linker, signing, device operation,
installation or boot is executed. Component count remains23; three old injection
rules and eight patch-site files remain. All798 deleted uninstalled builds stay
absent, with no current migration candidate. Finish the full migration and
obsolete-path audit before building; installation and boot still require the
user's later explicit instruction.
