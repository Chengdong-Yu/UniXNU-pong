# Independent native UIM lifecycle424

Native subscription information now reads an independent UIM session instead
of depending on IMS setup. The controller owns this shared card producer; IMS
owns only its IMS/IMSA clients. An IMS allocation/bind/query failure therefore
does not erase the actual card observation or terminate its UIM subscription.
The old UIM setup, query and indication implementation is removed from the IMS
component rather than retained as a fallback.

The producer allocates its own real native logical UIM client, confirms the
actual card-event mask and reads the complete bounded CardStatus payload. The
physical slot is explicit. The selected primary GW application is taken from
the actual response; a locked, unselected, omitted or erroneous card is never
promoted to READY or represented as a successful empty slot. This change does
not add secondary-GW selection, full card identity or personality fabrication.

Card/application changes, observation expiry and start/stop advance a local
observation generation. This is a lifetime marker, not a subscriber identifier.
Newer indications supersede older queries. A changed or expired observation
revokes dependent IMS state while the UIM producer continues to monitor the
physical card. IMS registration responses and notifications require its exact
card observation generation and fresh real card state.

After all IMS wire replies, native query handlers check the authoritative UIM
producer again before constructing a response. Both channel and card generations
must match. A card change delivered on the other producer queue cannot satisfy
a newer response using the earlier copied READY observation.

The UIM producer bounds observers and coalesced refresh waiters at16 each.
While its confirmed subscription is active, it renews actual CardStatus evidence
every30seconds;45seconds remains the freshness limit. Only one status query is
in flight. This reads status without selecting/unlocking an application, changing
radio settings or writing SIM data. A failed setup/query preserves its error and
withdraws stale evidence; it does not retry setup or reset/reboot the modem.

Original getSubscriptionInfo now directly refreshes that producer. Actual card
ERROR remains an error with its physical error code, and unknown state remains
an error. Original slot compatibility contexts and native subscription arrays
are still used. IMS query failures retain their actual cause independently.

The listener accepts separate UIM and IMS observations. Subscription-change
notifications depend on the UIM lifecycle, so an IMS failure alone cannot become
a false subscription change. Native IMS notifications require matching card
generations. Locked publication revisions serialize the merged observations;
peers reject an older revision even if concurrent producers deliver it later.
Generation invalidation also publishes withdrawal, preventing queued old state
from refilling a cleared view. No invented deregistration event is sent.

All nine components compile, and the arm64e framework-linked library links and
signs. Controller startup, shutdown and explicit reopening now include the
independent card producer. No listener/controller activation, launch selection,
service-port handoff, installation or boot ran. Actual native client and device
behavior remains unqualified.

Five original injection rules and eleven patch-site source files remain. No
original-process adapter is declared replaced by this component refactor. Full
identity, remaining permissions and native/legacy NAS/call/SMS/data contracts
still require implementation. No tests, benchmarks, image verification/readback,
full backup or device action ran; the complete migration goal remains active
and deployment remains held until later explicit authorization.
