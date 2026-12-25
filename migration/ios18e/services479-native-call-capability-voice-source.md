# Native call-capability voice source479

This round continues the libpong-ims18 injection item. The independent IMS
component now produces one coherent actual voice-registration observation
for both the existing original registration reply and the pending complete
call-capability interface. The old client's enabled/availability replacements
are not a source of truth for this producer.

Original22G100 inspection establishes the complete query path: the SPI-gated
getCallCapabilities:completion: selector resolves the genuine native slot,
calls CallControllerInterface, and performs the query on CallController's
own queue. The controller builds a native capability map; the service callback
then fills all six fields of the original CTCallCapabilities secure model.
Its Wi-Fi availability is the actual IMS-voice-registered state AND the
actual IWLAN state. Its VoLTE availability is that same registration state
AND NOT IWLAN. Configuration enabled is not either availability predicate.

The own shared imsVoiceState consumes the actual correlated IMSA registration
and service observations. It requires live allocated/bound clients, actual
subscriptions, ready card, nonzero session/card/channel generations and fresh
source receipts. Actual registered IMS plus FULL voice service produces voice
registration; limited service is not ordinary voice registration. Actual
nonregistration or no FULL service gives both IMS calling fields false.
With FULL voice and concordant actual WWAN registration/service bearer inputs,
Wi-Fi availability is false and VoLTE availability true. Missing bearer or
unreviewed WLAN/IWLAN backend mapping leaves both calling fields unknown while
retaining the actual voice-registration fact. No enabled bit, NAS signal level,
software phone identity or kernel-provider ownership fills those observations.

The existing original CTIMSRegistrationStatus response now uses this shared
producer. Actual SMS service remains separately observed and validated. A
missing channel/generation, unknown registration state, malformed enum or
stale observation returns an error. The result retains the oldest relevant
card/registration/service receipt and the original generations, without
renewing time during construction. No new service, component or native
endpoint is selected.

Authoritative UIM confirmation before a query reply now also requires exact
sameApplication equality before replacing the copied card observation.
The existing IMS and VoLTE notification composition checks the same equality
in addition to card/channel generations. An application change cannot be
covered by overwriting an older IMS card copy with a newer card timestamp.
This remains own result construction through original interfaces; no client
method or executable page is changed.

The focused audit records all six actual native fields and their separate
remaining requirements:

| Native field | Actual source and present migration limit |
| --- | --- |
| isWifiCallingAvailable | IMS voice registration and IWLAN state; actual WWAN gives false, unknown WLAN/backend mapping stays unknown. |
| isVoLTECallingAvailable | IMS voice registration and non-IWLAN state; concordant actual WWAN is supported by the shared source. |
| isCSCallingAvailable | Original voice-support predicate AND its CS-attachment or IMS-voice state; full CS source/consumer remains required. |
| isEmergencyCallingOnWifiAllowed | Actual carrier E911-over-ITech policy plus the original emergency APN fallback; unfinished. |
| isEmergencyCallingOnWifiAvailable | Actual Wi-Fi/emergency gate, carrier policy, regular voice IWLAN or real emergency data context; unfinished. |
| isCarrierSupportsEmergencyCallOnWifiNoLimit | Actual carrier Voice/E911OverITechNoLimit policy; unfinished. |

Original TU inspection additionally proves that supportsTelephonyCalls goes
through telephonyCallSupport and native client state. VoLTE support and enabled
read native sender-identity capability objects; current availability searches
the actual sender-identity collection. These are separate from DMS modem
support, native CTCallCapabilities and a setting ACK. Their old four method
replacements cannot be retired by a six-field object alone.

The original full getCallCapabilities and callCapabilitiesChanged surfaces
remain absent in the independent listener because their complete evidence
is not ready. No partial object with default-false unknown fields is emitted,
and no stub returning synthetic success is added. Complete carrier/APN/data,
sender identity, call/source/emergency/media and coherent native service/QMUX
ownership remain deletion requirements for this injection item. Other items
remain in the full migration inventory; no old rule is retired here.

The focused hook/reference audit and full source audit run together. There
are25 own components,656 manifest paths, three old rules and eight patch-site
files. All798 deleted uninstalled products remain absent. Source is uncompiled
and unlinked; the service remains unactivated and there is no current candidate.
Only source/ABI, AST/JSON/TOML, reference/manifest/retirement and whitespace
inspection runs. No tests, native target functions, signature/hash checks,
compiler/linker/signing, device operation, installation or boot runs. Complete
all migration and obsolete-path audit before building; installation/boot stay
held for later explicit authorization.
