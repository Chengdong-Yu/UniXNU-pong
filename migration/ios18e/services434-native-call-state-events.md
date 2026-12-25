# Native call state events434

Original selected call-state notifications use legacy numeric CTEvents. The
modern Call delegate only reports capabilities. Original registration sends a
one-way kRegisterNotification/kUnregisterNotification request with signed kEvent.
The reviewed private events are status1, alerting2, subtype3 and identification4.
Their actual native entitlement category is spi3. Public paired events156..161
also consult original application-notification-state restrictions and need their
own complete native policy. Public list admission or phone mutation grants do
not imply private call-event access.

New NativeLegacyCallEvents source parses these four original private
registrations with exact bounded fields and creates original generic CTEvent
messages. The envelope carries kEvent, kNotificationEvent, kNotificationDict and
kNotificationAdditional. Its kCTCallProcessing payload contains the existing
reviewed native call model. The original client runs its own native call factory
and notification dispatch; this service never writes client memory or invokes
an internal image offset. Identification updates request the original native
call-cache invalidation path.

The controller now feeds coherent actual VOICE/UIM/list-model observations to
the accepted-peer component. A peer receives only registered actual state,
alerting, LTE subtype or allowed-number changes. Live spi is checked at
registration, publication and actual send. Unknown events, unsupported public
policy and registration-all variants are rejected rather than falsely accepted.
Unregistration removes only its own unsent event type. Already submitted native
messages cannot be recalled and are not claimed to have been recalled.

Publication and delivery are bounded: one pending latest observation,128 queued
events per peer and one actual XPC send/barrier at a time. The barrier marks
transport send completion, not client processing or media readiness. A blocked
send expires after30 seconds. Actual source freshness expires after15 seconds.
A publication gap, unknown/error state, malformed model, overflow, grant loss or
a formerly live call disappearing without an observed end withdraws subscribed
peers through actual connection cancellation. It never fabricates a disconnect
event or a zero-call success to hide missing state. Coalesced observations can
therefore require the native client to reconnect and obtain fresh state; this
source does not claim lossless event history.

The existing native control ACK, native network call state and physical media
completion remain separate. This change emits no audio-active/inactive,
call-control-failure or cause event without its actual producer and policy.
Dial, emergency/alternate/carrier/multicall/source policy, public application
event restrictions, remaining event domains and genuine call audio still need
completion, along with the other cellular and hardware migrations.

This is uncompiled source work under the user's build hold. Only bounded
native ABI/source inspection, metadata parsing and whitespace inspection ran.
No main/job/native port ownership handoff, device action, install or boot is
selected. All798 deleted uninstalled products remain absent; no installable
migration candidate exists. Five old injection rules and eleven patch-site files
remain; no old adapter is retired at this stage. Complete all source migration
and full retirement audit before building. Installation and boot remain held.
