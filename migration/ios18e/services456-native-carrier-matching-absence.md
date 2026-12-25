# Native carrier matching absence456

The owned device-resource read now distinguishes an actually observed empty
device match from a failed directory read. This matters when the actual device
configuration has no matching overlay in a particular bundle. Neither outcome
is promoted to final carrier policy or an invented successful base-only merge.

The original combined findMatchingFile wrapper returns the same empty vector
for both cases. Source454 therefore rejected that ambiguous result. Further
inspection establishes two genuine exports that the wrapper itself uses:
FileSystemManager's static directoryContentsAtPath returns a success bool and
fills a native string list; findMatchingFile_Internal consumes that same list
and returns the ordered native string vector. The call site passes path, list
and a false full-path flag, with no instance receiver. The actual implementation
confirms its list links and count. The own source now uses these exact original
exports with the selected build/image and native string/list/vector ABI checks.
The combined-wrapper binding and its blanket empty-result rejection are removed;
there is no fallback to a second implementation of filename policy.

The original directory reader's actual list order goes directly to the original
matcher. Sorting only records membership for coherence checks. The observed
directory is pinned before/after the native calls, with its actual identity tied
to the chosen candidate. Leaf names, duplicates, count and total name bytes are
bounded. Required base/Info entries must exist, and the complete returned
top-level membership must equal the separately observed bundle tree before
signature admission. Repeated native reads/matching must retain that membership,
actual hardware and matching order through final resource checks. A false native
directory result returns an error. Its ABI exposes no NSError out parameter,
so a stale POSIX errno is not used to invent a more specific Foundation error.

Only a successful bound directory input followed by the original matcher can
produce NoMatchingFile. That explicit state retains actual hardware, directory
membership, chosen candidate and first directory receipt; override and composed
dictionaries remain nil. MatchedFiles requires nonempty exact file records and
both immutable merges. Inconsistent state/value combinations fail admission.
The oldest source receipt now includes the actual matching input in addition
to base and overlay bytes. The existing current UIM/resource/file checks,
45-second source limit and actual signature completion age remain unchanged.

This records genuine input absence, not a claim that native carrier policy can
skip every overlay or use the base as a completed fallback. Full original
layer ordering, generated-overlay reuse/equality/cache/trust, country/default/
activation identities, subscriber personalities, emergency APN and capability
consumers still require migration. Read-only inspection also confirms the
original generated-file writer uses native property-list serialization and
the selected user's Overlay directory. No generated file is written or selected
by this change, and no DER schema or opaque shared-reference ABI is assumed.

The source adds no native wire, endpoint, job, notification, log, persistence,
filesystem/SIM mutation or original-process modification. All source remains
uncompiled and unlinked. Only bounded source/ABI reads, Python AST, JSON/TOML,
selection/retirement and whitespace inspection run. No target function,
signature verification, hash, test, compiler, linker, signing, device access,
installation or boot is performed. Component count remains23, three old
injection rules/eight patch-site files remain, and all798 deleted uninstalled
builds stay absent. Complete all source migration and obsolete-path audit before
building; installation and boot remain held for later explicit authorization.
