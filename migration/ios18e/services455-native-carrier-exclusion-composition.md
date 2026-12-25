# Native carrier exclusion composition455

The owned device-configuration result now includes the original base-then-device
dictionary composition as a separate immutable value. Exact base bytes and each
device file, the device-only merge, original signature observation and actual
resource/UIM/device provenance remain separately available. No native client is
patched and this intermediate dictionary is not published as final carrier policy.

Tracing the caller of the original device-file selector establishes two distinct
merges. CarrierBundleUtilities first folds the ordered device-file dictionaries
with its generic recursive dictionary merge. The original CommCenter then merges
that device result onto its existing base dictionary with a different helper.
After incoming keys have replaced or recursively merged prior values, this second
helper reads the incoming _Exclude value. When it is an array, it removes every
listed key from the result through native dictionary key equality and then
removes the _Exclude marker itself. A non-array marker does not enter that step.
No path expansion, dotted-key traversal, string conversion or array concatenation
is performed.

The own common merge now has an explicit internal exclusion-policy argument.
Device-file folding passes false; base/device composition passes true. Only a
pair of dictionary values recurses, matching the original branch. A newly
inserted dictionary is retained as an incoming value, so a nested marker inside
that unmerged dictionary is not recursively interpreted by an invented cleanup
pass. Exclusion processing happens after replacement, allowing removal of a key
introduced by the incoming layer too. The incoming list stays owned independently
while removal runs. Wrong-typed markers retain their original ordinary value
semantics rather than silently becoming an empty deletion list.

The composed result shares the existing bounded source pipeline and its
processing budget. The actual base dictionary is validated before composition,
the deletion-list iteration consumes work units, and the composed dictionary is
validated and deep-copied with immutable native options before admission. Any
parse, allocation, bound, current-state or provenance failure returns an error
without an intermediate successful result. No source receipt or actual signature
completion time is advanced by composition. The final resource/current UIM/device
and age checks still apply.

The same original higher-level caller also distinguishes generated overlay-file
reuse, equality and generation paths. This change neither executes those paths
nor substitutes an in-memory dictionary for their complete signature/cache
policy. Full native DER/PRI trust, MVNO/multimode/GSMA/global/country/default/
activation ordering and lifecycle remain required, together with emergency APN,
subscriber personalities and the actual six-field call-capability consumer.
No native wire, endpoint, job, notification, filesystem/SIM mutation, persistent
configuration cache or original-process change is added.

Current source remains uncompiled and unlinked. Only source/ABI, Python AST,
JSON/TOML, selection/retirement and whitespace inspection run. No target
function, signature verification, image hash, test, compiler, linker, signing,
device operation, installation or boot is performed. The eventual component count
stays23, with three old injection rules and eight patch-site files remaining.
All798 deleted uninstalled build files remain absent; there is no current
migration candidate. Complete the full source migration and obsolete-path audit
before building, and retain the installation/boot hold for the user's later
explicit instruction.
