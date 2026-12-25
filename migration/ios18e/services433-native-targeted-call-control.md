# Native targeted call control433

Original22G100 CoreTelephony Answer and End use one-way XPC messages. Their
immediate C API result reports local submission, not a modem ACK or connected
audio. The prior peer component required a reply port and would discard these
original controls. It now admits exactly the reviewed Answer/End one-way
envelopes through the same real peer/category, bounded admission, deadline,
lifetime and driver-write authorization checks. Dial and list reads still need
their original reply envelopes. A missing reply port does not authorize another
operation, and no reply port or kValid result is manufactured for a control.

The controller now routes original targeted Answer/End source through an actual
VOICE refresh, authoritative UIM state and the call UUID directory. It resolves
the exact current session/card/call lifetime and carries the matching immutable
invocation through the backend. The write guard requires the same operation's
live phone authorization, current mutation ticket and real target checks. Voice
and card observation ages are checked again at actual write submission. Stop,
expiry, peer loss, card/session change and stale UUID reuse revoke admission.
No absent UUID becomes EndAll. Unsupported disconnect causes are rejected.

Native source modes are Normal0, Relay1 and Screening2. The current targeted
physical path implements Normal; other modes require their actual source/media
policy. Direct QMI Answer22 handles a single incoming mobile-terminated phone/IP
call. Waiting, multiple live calls, setup/pre-alerting and other policy are
declined rather than silently receiving the wrong physical command. These
conditions are checked again after prerequisite reads. End remains explicitly
targeted. The primary [VOICE message schema](https://github.com/linux-mobile-broadband/libqmi/blob/main/data/qmi-service-voice.json)
documents the actual Answer22/End21 call-ID request and response fields.

Queued work also needs to respect modem frames already processed by the native
channel. QMI messages now carry an actual monotonic per-client receipt number.
The VOICE call snapshot retains that number, and mutation requests pass it
through the broker to the channel. Immediately before actual driver write, the
channel compares it with the latest processed frame for that owned client.
A newer frame, including an indication not yet delivered through the broker and
session queues, rejects the write with a local EAGAIN. Frames for another client
do not interfere. The counter is bounded to each of the existing64 clients,
resets with actual client/channel ownership and never wraps. It proves ordering
against processed observations; it cannot claim knowledge of unreported radio
state. No mutation retry or modem reset was added.

Completion consumes an actual matching QMI ACK and target ID. Post-command
state continues to come from real VOICE observation and reconciliation. The
frontend does not set a call active/disconnected, synthesize media readiness or
replace a model after local submission. A one-way request has no fabricated
response; errors remain actual backend outcomes, with existing POSIX mapping
only when a real reply envelope exists. Native asynchronous call-state/error
notifications still need their complete producer and registration path.

This remains an unactivated source migration. Dial, call waiting/multicall,
relay/screening, custom disconnect causes, SendToVoicemail, emergency/alternate
and carrier policy, native events, source/audio routing and remaining cellular
interfaces still require completion. In particular the original incoming-call
disconnect API can request SendToVoicemail; that intent is not treated as a
simple targeted End. No main/job/Mach port ownership handoff is selected, and
no old process adapter is retired at this stage.

As requested, no build, signing, tests or device operation ran. Source/ABI reads,
metadata parsing and whitespace inspection ran. All798 previously deleted
uninstalled products remain absent; no current migration candidate exists.
Five old injection rules and eleven patch-site files remain. Complete all source
migration and full retirement audit before building; installation and boot remain
held until later explicit user authorization.
