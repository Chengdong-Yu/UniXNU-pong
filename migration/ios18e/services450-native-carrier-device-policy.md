# Actual native carrier device policy450

The resource reader now observes each candidate's actual device-support policy
and returns its scoped result with the candidate. The original producer reads
supported_devices.plist separately from carrier alias scoring and bundle version
preference. This stage connects that actual source instead of treating a good
SIM prefix score as device compatibility or selecting by directory origin.

The file is opened relative to the retained actual bundle directory. Its exact
observed regular-file bytes are bounded to1MiB and read completely; short/extended
or changed reads are rejected. Native
[CFPropertyListCreateWithData](https://developer.apple.com/documentation/corefoundation/cfpropertylistcreatewithdata(_:_:_:_:_:))
decodes XML/binary data into an immutable dictionary. Parsing or I/O failures
remain errors rather than becoming positive support. File identity, size and
modification/change timestamps are checked around the read and again with all
other resource observations. An actually absent file is recorded and rechecked;
its absence means the native scoped rule has no device restriction.

The original supported-SIM override key comes from the candidate alias URL's
last component before target resolution. A typed dictionary for that exact key
replaces the base device arrays. A missing or non-dictionary override retains
the base rules. Typed SupportedDevices uses case-insensitive anchored-prefix
matching. Typed SupportedDevicesExactMatch uses exact UTF8 bytes. Either kind
of match satisfies the scoped predicate; empty typed arrays remain restrictive,
and non-string entries are ignored as in the native producer. If neither value
is a typed array, this rule does not restrict the device. The implementation
bounds arrays and the override dictionary to4096entries and relevant strings to
4096bytes. It neither creates a new rule schema nor mutates carrier resources.

The compared value comes from the original exported compatible hardware
configuration function in libTelephonyCapabilities, loaded only into the owned
service. The source pins22G100, verifies the export's owning module and declares
the actual native libc++ string return ABI. Missing/incompatible APIs and invalid
configuration text remain errors; no board string or device family is fabricated.
The observed configuration and policy-file identity accompany the scoped result
and are rechecked before completion. Source inspection establishes the interface;
actual ABI and runtime behavior still require the eventual build/device work.
No native target function was executed during this stage.

Additional ABI investigation corrected an earlier provisional interpretation:
the original metadata predicate requires a returned version string and a returned
bundle identifier string. Unique bundle creation is a step inside the identifier
getter. That predicate does not establish an independent filesystem cookie.
Original candidate construction also stores separate preferred/fallback lane
flags; resource origin cannot substitute for those flags. This stage records
those dependencies and does not prematurely implement a guessed final selector.

All positive scored resource candidates remain in the result, including a
candidate whose scoped device predicate is false. The eventual native preference
producer must consume that evidence with the original metadata/lane policy,
versions, signatures and overlays. The device flag alone cannot authorize a
configuration, prove SIM provisioning or establish emergency/call capability.
Full resource/locale/refresh monitoring, CarrierID/HomeBundleIdentifier routes,
native preference, trusted overlay loading and complete carrier consumers remain
unfinished, along with the remaining migration scope.

No new native wire class, endpoint, notification, value log or persistent cache
is added. The source performs no filesystem/SIM mutation, configuration write,
signature bypass or bundle executable load. Existing inventory/result/16-task
bounds remain. The builder source count stays23; only future metadata changes.
Current source remains uncompiled and unlinked. Source/ABI inspection, Python AST,
JSON/TOML, retirement/selection and whitespace checks run only. Three old injection
rules and eight patch-site files remain; all798 deleted uninstalled products are
still absent. Finish the entire source migration and full obsolete-path audit
before building, and keep installation/boot held for later explicit authorization.
