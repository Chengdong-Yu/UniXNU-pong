# Actual subscriber home-network source443

Original CTCallCapabilities contains six independently produced fields. Its
native CallController producer obtains current CS/IMS/call state separately
from emergency Wi-Fi/APN and per-personality carrier settings. In particular,
E911OverITechSupported and E911OverITechNoLimit are carrier inputs, not facts
established by a successful IMS client allocation or registration. This source
investigation identifies the remaining dependency instead of substituting a
default-false model or advertising a complete call-capability replacement.

Carrier selection needs actual subscriber network information. The UIM producer
now implements a bounded read-only home-network operation using the actual IMSI
and EF_AD on the selected SIM/USIM application. The four mandatory EF_AD bytes
include the explicit MNC-length field; two- and three-digit MNCs retain their
actual digits and leading zeroes. A zero/unknown length or an alternative identity
scheme remains unavailable; a reserved length or malformed reply is an error.
The file and field interpretation follow
[ETSI TS31.102 section4.2.18](https://www.etsi.org/deliver/etsi_ts/131100_131199/131102/18.06.02_60/ts_131102v180602p.pdf).
No prefix-length guess or operator database substitutes for the actual card field.
Legacy cards unable to supply the mandatory prefix read retain their native
error; no speculative file length or alternate file selection is added.

The existing IMSI reader still confirms physical CardStatus before and after
its read. The compound operation checks its returned card/application/channel
lifetime, reads EF_AD on that same selected application, and submits another
new CardStatus command after the second file read. It rejects replaced cards,
application changes, stopped sessions, stale operation completions and mismatched
transport generations. Freshness uses the oldest actual file observation, with
the existing45-second bound. A newer field cannot extend an older IMSI result.
Real QMI/card errors and encrypted/deferred/malformed payloads remain errors.

At most one home-network operation runs, with coalesced waiters included in the
same16-total identity/home callback budget, including internal IMSI work. Existing
status-read bounds remain separate and unchanged. Read requests are limited to
the reviewed ICCID, IMSI and mandatory EF_AD prefix; no arbitrary SIM-file API,
unlock, selection, update, radio mutation, reset or automatic startup read is
introduced. The operation returns only an MCC/MNC pair. Full IMSI and AID data
remain internal to their existing query lifetimes, with no value logging,
persistent cache, error-detail copy or broad state publication.

Original CTXPCMobileSubscriberCountryCodeRequest and
CTXPCMobileSubscriberNetworkCodeRequest report requiredEntitlement1 and complete
through original NSString/NSError handlers and CTXPCSimCommonResultResponse.
The listener now accepts those exact original request classes, evaluates the
original grant getter, validates their original slot context and creates the
original response class. A public country-code query returns only the actual
three-digit IMSI MCC and does not depend on an available MNC-length field. The
network-code query uses the actual EF_AD-qualified MNC. The prefix exception
does not admit unknown request classes or expose full IMSI/ICCID; those retain
their original identity5 grant. Peer revocation is checked before the reply.
These public home-network inputs do not become a serving network, current call
country or a completed subscriber personality.

Complete carrier/MVNO profile selection, signed override/native configuration
loading, emergency APN policy, sender identities and six-field call availability
remain unfinished. The old call-capability/controller adapter therefore remains
explicit. This stage retires no additional injection rule: three rules and eight
source files with patch sites remain. Full call operations/audio/media, SMS/data,
complete native events/lifecycle, actual Apple2 Metal, BBU/context/RFS and coherent
service main/launch/native-port/exclusive-QMUX ownership remain in scope.

Current source is uncompiled under the user's instruction to finish the entire
migration source and obsolete-path audit before building. Only bounded native
ABI/resource/source inspection, primary-standard reading, metadata parsing and
whitespace/source-selection checks run. No compiler, linker, signing, tests,
image verification, device operation, installation or boot runs. The798 previously
deleted uninstalled products remain absent. Installation and boot remain held
until later explicit authorization even after the eventual complete migration,
full source audit and build.
