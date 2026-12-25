# Native call cause events461

The independent service now delivers the original CallCauseCode event7 and
its public subscription160 from the actual ended-call model. It shares the
existing native list/status source, call UUID/lifetime, real QMI reason-to-CSI
conversion, original client factory and bounded event delivery. No original
process is loaded, patched or used as an event trampoline.

The selected original event inventory maps7 to the original cause-notification
name. Its authorization table requires private category3, and its paired public
event mapper returns160 with public category1. Original client inspection
establishes the generic event contract: resolve the base event name, decode
kNotificationDict, read kCTCallProcessing from kNotificationAdditional, create
or update the client's own CallRef and add that object before notification
delivery. The factory extracts the CSI cause from kCallFlags bits8..15. This
path works with event7 and requires no new invented cause-value key, client
setter or write into native process memory.

The own event codec now admits exactly7/160 alongside the existing reviewed
IDs. The public ID remains an internal subscription/filter value. Both wire
event keys contain the native base7, preserving the original reverse-name
lookup. The payload uses the current actual ended call's existing native row;
an active or other non-ended row is rejected for the cause event. The original
client applies its CSI flags through the same reviewed factory as list/status
updates. Unknown event IDs, including the still-unimplemented control-failure
and alternate domains, remain unsupported.

The producer queues cause only when a real call is first observed ended,
transitions to ended, or its actual ended CSI value changes. It queues the
corresponding state row first, then the cause row. An unchanged later list
does not replay the event. The model already requires fresh, coherent real
raw/native reason evidence for an ended row, retaining its original source
receipt and receive sequence. A missing or stale reason cannot create a
no-error cause. No network failure is inferred from a disappeared call or an
unsuccessful host operation.

Private delivery rechecks the actual peer's SPI grant. Ungranted registration
of the base event follows the original public pairing; public delivery still
requires a fresh original RunningBoard application-policy observation. Public
payloads blank number and name even for an otherwise SPI-entitled peer, while
private identity disclosure keeps its separate live grant. The existing
requested-to-admitted route map preserves exact unsubscribe intent and removes
queued messages when their actual subscription is removed.

The event owner retains the model's oldest required list/end-reason receipt
for each queued message. A newer publication cannot renew an older cause's
15-second source age. Existing32-peer admission,128 queued messages per peer,
single send/barrier, application-query limits, blocked-send deadline and
observation-gap withdrawal remain. Stop, source error/expiry, missing live call,
overflow or grant loss withdraws subscribed peers; no fabricated event fills
a gap. Registration and receipt remain IPC/source observations, not modem,
call-media or audio readiness.

The cause event is distinct from ControlFailure6/public159 and alternate
104/public161, whose operation-specific sources and complete native contracts
still require migration. Full event masks/registration-all, command/source/
emergency/multicall policy, audio/media, carrier personalities/capabilities,
SMS/data and coherent service ownership remain unfinished, together with all
remaining hardware and obsolete-path retirement work. This stage does not
retire the shared call adapter prematurely.

Only source/ABI, Python AST, JSON/TOML, selection/retirement and whitespace
inspection run. Current source remains uncompiled/unlinked; no target function,
signature verification, image hash, test, compiler, linker, signing, phone
operation, installation or boot is executed. Component count remains24; three
old injection rules and eight patch-site files remain. All798 deleted
uninstalled build files stay absent, with no current candidate. Complete all
migration source and the full obsolete-path audit before building. Installation
and boot remain held for the user's later explicit instruction.
