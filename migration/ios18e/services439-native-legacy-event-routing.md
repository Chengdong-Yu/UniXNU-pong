# Native legacy event routing439

The original CoreTelephony C client registers the base event obtained from a
native notification name. Original CommCenter first checks that event's authority;
when it is unavailable, it may store the corresponding public subscription ID.
Status1, subtype3 and identification4 map to156,157 and158. Alerting2 has no public
partner. Public IDs participate in server filtering and application-state policy;
they are not the event numbers that the original client decodes into CF names.

The independent server now implements that original registration conversion.
Private registration still requires live spi. An ungranted reviewed base event
gets only its actual public route, whose sends remain gated by the real native
RunningBoard application state. Unknown domains and unsupported event families
still return errors. The service records requested-to-admitted routes separately.
Unregister removes the route actually established for that request, without
needing a current grant. An explicitly requested public route remains independent.
Effective subscriptions are rebuilt, and no-longer-subscribed queued events are
discarded. A returning native state query remains bound to its unique queued
event sequence; it cannot authorize another event after unsubscribe.

The original paired sender filters with public156..158 but leaves base1/3/4 in
both kEvent and kNotificationEvent on the transmitted dictionaries. The native
reverse-name decoder has no public names for156..158. Source serialization now
retains the base IDs in both fields, while public subscription IDs stay internal.
The actual original client continues constructing its own call and CF event.
No client method, image, data structure or return value is replaced.

The original public event producer also copies its actual call metadata and
explicitly blanks kPhoneNumber and kCallName in the public copy, independently
of peer grants. That rule differs from the existing list-query disclosure check.
The new event serializer follows the public producer's rule even when the peer
also holds spi. Other actual native metadata remains present when supplied;
unknown country/name/network inputs are not fabricated. Private event identity
still requires live spi at actual send. The list-query disclosure policy remains
separately scoped to its original native handlers.

The event client, like Dial, defaults an absent MCC field to0 and passes it to
the original call factory, which would form a spurious "000" country string.
The current producer has no actual call-country input. Events therefore carry
the factory's original explicit unknown MCC65535, preserving unknown country
without extending the separate list-query wire contract or guessing a serving
country from the SIM.

The legacy dictionary parser/server also accepts the original exact kPing
request. Original CommCenter's handler is a no-op. An actual received request may
receive its real empty reply envelope, or finish one-way, solely as IPC liveness.
It adds no kValid, call list, modem readiness or successful hardware operation.
Ping cannot pass the targeted Answer/End intent selector or invoke a QMI command.

These corrections complete missing source contracts discovered by inspecting the
actual original client/server path after438. Current source remains uncompiled
under the user's complete-migration-before-build instruction. Only bounded native
ABI/source reads, Python/JSON/TOML parsing and whitespace/source-selection checks
ran. No compiler, linker, signing, tests, image verification, device operation,
installation or boot ran. Previous deleted build products remain absent.

Public159/160/161 correspond to control failure, cause code and alternate status;
they must not be invented as generic call-end events. Their actual producers,
register-all/event masks, continuous application lifecycle, full native call and
carrier/emergency/multicall/audio behavior, SMS/data, coherent service ownership
and the remaining hardware/process replacements remain unfinished. Five old
injection rules and eleven patch-site files remain. This stage retires none.
Complete all migration source and obsolete-path audit before building; even
after that, hold installation and boot until later explicit user authorization.
