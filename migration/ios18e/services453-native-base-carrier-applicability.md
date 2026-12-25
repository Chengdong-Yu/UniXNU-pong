# Native base carrier applicability453

The resource producer now has an ordinary base-configuration read connected to
actual SIM candidate preference and original signature admission. It returns
the selected carrier.plist's exact bytes and immutable native dictionary only
after successful signature and applicability observations. No caller supplies a
filesystem path, signature key, success flag or replacement carrier model.

Original ABI inspection shows that the carrier file object retains its selected
path, with a separate base-file path. The inspected applicability producer takes
the selected path's basename and tests it with CFEqual against SupportedSIMs.
When that value is not a typed array, it tries SupportedCountryIds. Empty arrays
and non-matching values fail. This is distinct from alias prefix scoring and
does not derive a country or full subscriber identity from an operator prefix.
The own base reader now applies that exact predicate to the actual selected
ordinary alias. Native default, Unknown and country objects retain separate
semantics; this ordinary API does not silently substitute those routes.

The source opens carrier.plist relative to the retained actual bundle directory,
requires a regular file with an observed extent at most1MiB, reads it completely
and confirms EOF and before/after identity. Resolved links must remain inside
the selected bundle. The initial observation must match the surrounding bundle
tree record. After the original signature call and tree comparison, a new exact
file read must have identical bytes and identity. No file hash, backup copy,
configuration write or executable load is introduced. The current task performs
none of these runtime reads or signature calls.

The exact observed bytes are decoded through native CFPropertyListCreateWithData
with immutable options; its actual parse error is preserved. Only a dictionary
can supply configuration. The typed applicability array is bounded to4096entries
and relevant strings to4096characters. Successful exact membership creates an
internal base record containing immutable NSData/dictionary, actual file identity,
selected candidate index, alias, list kind and oldest file receipt. It retains
the actual original signature type/key/receipt separately. No intermediate
failed parse or mismatched input is published as a partial successful result.

After configuration admission, the existing resource checker observes the base
file identity again and the authoritative current UIM state is rechecked. The
final result requires the requested signature/base records, matching chosen index,
45-second source/base age and the existing one-second signature receipt bound.
Later validation cannot renew the actual signature receipt. Native errors and
stale/replaced observations remain failures, without retries, SIM changes or
automatic restart.

The returned bytes are immutable in the owned result. The surrounding filesystem
checks are bounded observations rather than an atomic filesystem or a guarantee
against an adversarial concurrent rewrite. Full original applicability and
loading for country/default/activation identities, native DER and device/MVNO/
multimode/GSMA overlays, emergency APN, subscriber personalities and six-field
native call capabilities remain unfinished. The base dictionary alone is not
the final merged native carrier policy or evidence of a working modem service.

The source adds no native IPC, endpoint, notification, value log or persistent
configuration cache. It shares the existing retained-task and resource bounds.
The component count remains23. Current source stays uncompiled and unlinked under
the user's instruction: only source/ABI, Python AST, JSON/TOML, selection/retirement
and whitespace inspection run. Three old injection rules and eight patch-site
files remain; all798 deleted uninstalled builds are absent. Complete the whole
source migration and obsolete-path audit before building. Installation and boot
remain held for later explicit authorization.
