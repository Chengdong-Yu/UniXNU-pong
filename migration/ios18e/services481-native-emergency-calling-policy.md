# Native emergency-calling policy481

This round continues the libpong-ims18 injection item. The independent
component now contains the original three emergency Wi-Fi policy predicates
with separate typed source observations, freshness and lifecycle checks.
This is policy composition only. Its genuine source providers and the full
native capability query/notification remain unfinished.

Original22G100 inspection establishes these distinct inputs:

| Input | Required native observation |
| --- | --- |
| W | Actual original WifiStatus, unavailable0 or available1. |
| S | Voice/E911OverITechSupported from complete current admitted carrier policy. |
| A | Whether actual emergency CB_APN_Storage selection returns an APN for purpose0x40000, original options0/1. |
| Vw | Actual IMS voice registration on the native Wi-Fi route. |
| C1 | Actual getContextConfiguredByMask for this slot, emergency purpose0x40000 and original selector1. |
| N | Voice/E911OverITechNoLimit from complete current admitted carrier policy. |

The three predicates are allowed=S OR NOT A;
available=W AND ((S AND Vw) OR C1); and noLimit=N. The allowed fallback is
specifically observed absence of the selected carrier emergency APN. UI
AttachAPN presence, an empty unqualified array or a failed storage read is
not that observation. Original native lookup defaults belong to its actual
qualified lookup; incomplete own carrier layers cannot supply them.

A material source correction was established before construction or target
execution: C1 is configured-context state, not an active bearer. The original
DataServiceInterface dispatch reaches the concrete DataServiceController
method whose native diagnostic name is getContextConfiguredByMask. It reads
the selected context's configured flag. The own input therefore uses
configured, preserving the original selector without guessing additional
family semantics. Prior working descriptions that called this an active
emergency data context were too broad. A configuration receipt, network
attachment and data activation remain separate evidence.

Original APN inspection separately confirms that the allowed fallback obtains
storage mode3 and requires the original CB_APN_Storage type before purpose
selection. The concrete implementation has additional purpose, technology
and selection filters. This round does not reimplement those uncompleted
filters or turn a missing provider into an absent APN.

The own composer accepts optional observations from separate internal Wi-Fi,
carrier, APN and data providers. These are private producer types, not IPC
request objects. Missing providers and unobserved values remain unknown.
An actual supplied source error is returned unchanged. Known Boolean
branches can prove their result while unrelated values are unknown; no
default false or fabricated success is substituted. Unreviewed WifiStatus
values return an unsupported error.

Every supplied subscription source carries its actual source generation,
native slot, card/channel generation and original observation receipt. The
composer checks them against the current ordinary calling observation.
Global Wi-Fi has a separate nonzero generation and receipt. The result
retains all source generations, IMS/NAS bindings, physical/native slots and
the oldest relevant receipt; it never renews data age at construction. The
owner still needs its actual reviewed mapping and final publication checks.
A typed object alone is not evidence that its provider is implemented.

No new source reader, native endpoint, capability object, notification, job
or modem/native-port handoff is activated by this change. Complete final
carrier lookup, actual Wi-Fi state, filtered CB APN presence and configured
emergency data-context providers must be connected before full native
capabilities can publish. TU sender identity, complete calling/source/media
and coherent independent service ownership remain part of this same item.
The other injection and hardware obligations stay in the full goal.

Focused hook/reference and full source audits accompany this source work.
There are25 own components,658 manifest paths, three old injection rules and
eight patch-site files. No old rule is retired. All798 removed uninstalled
products remain absent, and there is no current candidate. Source remains
uncompiled/unlinked and the independent service unactivated. Only source/ABI,
AST/JSON/TOML, reference/manifest/retirement and whitespace inspection runs.
No tests, native target functions, signature/hash checks, compiler/linker/
signing, device operation, installation or boot runs. Finish all migration
and obsolete-path audit before building; installation/boot remain held for
later explicit authorization.
