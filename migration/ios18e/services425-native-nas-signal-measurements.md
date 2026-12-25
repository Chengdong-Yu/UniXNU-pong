# Native NAS signal measurements425

The independent cellular service now has a real NAS client on its shared native
QMUX broker. Controller configuration requires a separate explicit NAS binding,
in addition to IMS binding, physical UIM slot and native CT slot. It does not
convert one identifier into another. The selected native provider's NAS
BindSubscription operation must actually succeed before indication registration
and signal queries begin.

The client subscribes to real NAS signal indications and queries GetSignalInfo.
It parses bounded, unique TLVs and retains LTE and NR measurements separately.
Out-of-range optional measurements remain unknown; a successful query or empty
measurement set is not radio registration, signal strength or SIM readiness.
The public query/indication layouts follow the primary
[libqmi NAS schema](https://github.com/linux-mobile-broadband/libqmi/blob/main/data/qmi-service-nas.json).
The bind uses the selected UniXNU/Pong NAS provider's actual subscription contract
and preserves its real refusal instead of selecting a default subscription.

The session requires the independent UIM producer's selected READY application
and exact card/channel generation. Card changes, expiry or transport failures
withdraw the old signal observation and release only this client's resources.
Refreshes coalesce within16 waiters, accept newer indications over older query
responses, and recheck UIM after the NAS reply. While subscribed, actual status
queries renew measurements every10seconds with45second freshness. No radio
enable, application selection, SIM write or modem reset is introduced.

The original private signal-measurements request now reaches this producer
through the native request envelope. Its own response constructs the original
CTSignalStrengthMeasurements and secure response classes. Original native model
metadata and producer inspection confirm NSNumber double properties; reviewed
actual RSSI/RSRP dBm and RSRQ dB populate their corresponding fields. Missing
fields remain nil, and SNR conversion remains pending. Both the NAS session and
native handler recheck the authoritative card lifetime before a reply.

The native model has one set of measurements. When both LTE and NR are reported,
this handler returns ENOTSUP until an actual serving/display-RAT producer can
select a bearer. It does not combine values from different radios or infer a
display RAT from TLV presence. Full descriptor/personality contexts, signal bars
and native signal-change notifications still require their actual producers.
Only the already reviewed native slot compatibility context is accepted here.

Native authorization inspection distinguishes public signal strength category8
from private category3. The new measurements request inherits the private
subscription category and remains behind the listener's actual live spi grant.
This change does not admit the separate public signal-strength request or expand
connection policy based on a guessed entitlement. No native request method,
result or executable page is replaced.

Controller startup begins NAS and IMS independently after UIM setup, waits for
both actual startup completions and preserves an actual failure. One component's
setup failure does not close the other's channel or erase UIM state. Stop and
explicit reopening include all consumers and retain the actual close-result,
generation and read-buffer lifetime rules.

All ten components compile and the framework-linked arm64e library links and
signs. The service remains unactivated; no main, launch job, ownership handoff,
runtime package, installation or boot was selected. The signal bars injector
remains until its native replacement is complete. Five old injection rules and
eleven source patch-site files remain, and the full migration goal is incomplete.
No tests, benchmarks, image verification/readback, full backup or device action
ran. Hardware/native client behavior remains unqualified and deployment held.
