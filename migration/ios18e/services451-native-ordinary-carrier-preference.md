# Native ordinary carrier resource preference451

Actual resource observations now include the selected22G100 ordinary SIM-info
preference. The original ordinary lookup call enables its general/fallback lane.
This stage implements that concrete call path from actual SIM scores, bundle
metadata and device rules. CarrierID, HomeBundleIdentifier, unknown/default and
country paths remain distinct requirements, with no fabricated identities or
guessed fallback substituted for their native producers.

Per observed alias directory, the producer retains a highest-scoring general
candidate and a highest-scoring preferred candidate. Equal scores keep the first
observed inventory row, matching the original comparison. An actual version
string and identifier string admit the native direct branch. Otherwise the
existing actual device-rule result determines preferred eligibility. Metadata
presence means a string was observed, including an actual empty string; it does
not become a signature or provisioning assertion.

The resource reader now follows this branch order too. It skips independent
supported_devices.plist work when both metadata strings were observed. Its device
observation is optional and remains unknown on that branch. It never fills the
field with a fabricated true value. Missing metadata requires the actual device
rule; its read, parsing and stale-observation errors remain errors. This prevents
an unused policy read from rejecting a candidate the original ordinary path
admits directly.

If only one directory has a general match, the reviewed ordinary call takes that
directory's general lane directly. If both directories have a match, the producer
submits System fallback, System preferred, User fallback and User preferred records
to an actual-identifier map. An absent identifier uses the original string
conversion's empty key; no identifier is generated. Records with larger scores
replace earlier records. For equal scores, both versions must exist before the
original numeric version function can replace a record. Equal versions prefer
lane0 over lane1. An absent version preserves the current record instead of
inventing a version zero. Origin remains independent of the lane flag.

At most four records remain before identifier merging. Their order follows the
reviewed native two/three/four-record comparisons and final best-record fold.
The source keeps the native comparison sequence when missing versions make
same-score records incomparable. It does not add an identifier/path/directory
tie-breaker or rely on a generic sort's assumptions about those records. Native
comparison failures are latched and returned; a later successful comparison
cannot clear an earlier failure.

The result retains all actual resource candidates and adds preferred/general
lane indices, ranked records and a chosen candidate index. No positive match
returns an explicit empty choice. It does not select a made-up default bundle.
Observed store/card/channel provenance and freshness are checked before the
preference and before it returns. The existing resource reader then revalidates
all observed files and the authoritative current UIM state after choosing. Its
retained-work, inventory, metadata and result bounds remain unchanged. There is
no new native wire class, endpoint, notification, persistent cache or value log.

The chosen record is a resource preference, not trusted or loaded configuration.
Signature/DER validation, device/MVNO/multimode/GSMA overlay loading, emergency APN,
subscriber personalities and native capability consumers remain unfinished.
Native cached resource discovery order, refresh/resource/locale monitoring and
full identity-specific paths still require integration and device qualification.
No bundle executable, target function, signing or filesystem/SIM mutation is run
during this source stage.

The component count stays23. Current source remains uncompiled and unlinked under
the source-first instruction. Source/native ABI inspection, Python AST, JSON/TOML,
selection/retirement and whitespace checks run only. Three old injection rules
and eight files with patch sites remain; all798 deleted uninstalled products stay
absent. Finish the entire migration source and full obsolete-path audit before
building. Installation and boot remain held for later explicit authorization.
