# Native serving and registration lifecycle426

The independent NAS client now subscribes to actual ServingSystem events and
queries GetServingSystem before signal measurements. It retains the modem's
registration state, CS/PS attachment, selected network, serving interface set
and optional roaming indication. Missing fields stay unknown. Complete bounded
TLVs, interface counts, enum ranges and duplicate interfaces are checked. The
wire definitions and enum meanings follow the primary
[libqmi NAS schema](https://github.com/linux-mobile-broadband/libqmi/blob/main/data/qmi-service-nas.json)
and [NAS enums](https://github.com/linux-mobile-broadband/libqmi/blob/main/src/libqmi-glib/qmi-enums-nas.h).

Registration is observed independently of signal power. A serving-context change
advances its own observation generation and withdraws the previous signal. A
signal query captures that generation; a later response cannot be assigned to a
different serving context. Newer indications supersede older queries. Interface
order is normalized as a set and never interpreted as a preferred bearer.

The native measurement response now selects the single supported LTE or NR RAT
in a fresh actual registered3GPP serving context. Signal TLV presence does not
select the RAT. Thus a reply containing LTE and NR metrics can produce the LTE
measurement when the real serving interface set explicitly contains only LTE.
A multiple-interface serving set, unknown network, missing measurement or changed
context returns an error. No default LTE/NR preference, radio registration or
signal success is invented.

The original private GetRegistrationStatus request now receives the original
secure response with its actual native NSString status. The producer resolves
the selected original framework's exported registration constants and validates
their owning image. Actual nonregistration, searching, denial and explicit
unknown states map to their corresponding native constants. Registered home or
roaming requires the real optional roaming value; a missing value cannot become
home by default. Emergency-only status is not inferred from signal or rejection.

Serving-only callers and signal callers share the bounded refresh pipeline with
at most16 total waiters. Registration replies complete after the serving read
and final authoritative UIM lifetime check; they do not require a successful
signal measurement query. Serving and signal errors revoke their respective
observations separately, preserving a real registered/nonregistered observation
when signal measurement fails. Transport, card and setup failures retain their
separate lifecycle effects. Signal events cannot postpone periodic serving-state
renewal. Existing10second query renewal and45second freshness remain.

This removes the previous selection based solely on the existence of one
measurement block and the coupled serving/signal failure behavior inside the new
service. It does not retire an original-process adapter. Private registration
and measurement requests still require the actual live spi grant and the reviewed
native slot compatibility context. Full descriptor/personality mapping, multiple
serving RAT selection, registration display policy, signal bars/events and the
remaining call/SMS/data/native legacy contracts are still incomplete.

All ten components compile and the framework-linked arm64e library links and
signs. There was no listener/controller activation, main or launch selection,
native service-port handoff, installation, boot or device action. Five old
injection rules and eleven patch-site source files remain. No tests, benchmarks,
image verification/readback or full backup ran. Device/native client behavior is
unqualified, the full migration goal remains active and deployment remains held.
