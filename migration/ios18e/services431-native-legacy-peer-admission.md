# Native legacy peer admission431

The selected original legacy dispatcher treats GetNextCallInfo/GetAllCallInfo
as public category1 reads. Its actual entitlement checker admits this category
without a grant. Dial/Answer/End use phone category6; the original checker
accepts phone or spi, with the legacy Calls.allow alternative. Public reads do
not confer mutation privileges. This resolves the connection-policy question
recorded in430; it does not complete the native call-model or media contract.

New NativeLegacyCallServer source accepts real XPC peer connections supplied by
the eventual service owner. The selected original libxpc entitlement API reads
the actual connection's audit-backed credentials. The component checks the OS
build and original symbol/image, keeps request categories tied to their actual
operations, and supports exact phone/spi array grants or the genuine boolean
Calls.allow form. No PID, UID, process name or caller-supplied permission grants
access. Requests, handler admission and successful replies recheck credentials.

Admission is bounded before handler queue submission:32 peers,8 pending requests
per peer and256 retained invocation objects across connected and retired peers.
Keeping old handler work alive after disconnect cannot replenish this last
budget. One timer expires30-second request lifetimes. Completion is claimed
once, uses the actual received reply routing token, and rejects unreviewed
one-way envelopes. Unknown commands/policies preserve actual error replies.
Stop immediately revokes service admission; disconnect, expiry and completion
revoke the affected invocation. This does not claim to undo an already submitted
modem command or to infer its acceptance from an IPC timeout.

VOICE mutation APIs now require an explicit live authorization function.
They check it before prerequisite work and forward it through the shared broker
to the native channel. The final check runs after all queue hops, immediately
before actual IOABP write submission, together with the current mutation ticket.
An expired/stopped peer or canceled ticket can therefore reject queued work
before that write. Real QMI acceptance, post-command call observation and audio
readiness remain separate; no automatic mutation retry was added.

This component does not bind a Mach endpoint, select a launch job, take over
CommCenter ports, route a call operation or modify an original process. The
future native call-model/media handler must retain the live invocation through
its asynchronous work and use its guard for the matching operation. Complete
call replies/events, emergency/alternate policy, audio, SMS/data and coherent
ownership handoff remain required before old adapters can be retired.

As requested, no compiler, linker or signing ran. Only native ABI/source reads,
metadata parsing, source inventory and whitespace inspection ran. The previous
uninstalled build products remain deleted; there is no current installable
candidate. Five old injection rules and eleven patch-site files remain. The
overall migration is incomplete, with installation and boot still held.
