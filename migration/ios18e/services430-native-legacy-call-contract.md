# Native legacy call contract430

The original selected CoreTelephony C call APIs use the legacy dictionary
transport. Dial is kCallModelDial; Answer and End have their own commands; list
reads use GetNextCallInfo or GetAllCallInfo. These are distinct from the modern
NSXPC call-capability methods. Native dispatch metadata assigns mutations to
phone category6 and these list reads to public category1. Public-category policy
still needs its original connection rules; it is not a fine-grained entitlement
string or permission inherited from another operation.

New source parses this reviewed native request subset with bounded field counts,
string/number lengths, original field names and exact numeric types. It preserves
call-type filters, source modes, list cookies and disconnect causes for the
future native policy layer rather than converting them into a guessed modem
operation. Unknown commands or fields are rejected. Answer and targeted End
require a16-byte data UUID. An absent UUID cannot fall into the original EndAll
variant or another call. A native error reply carries a positive kPosixError;
no successful empty list or kValid result is synthesized.

The original native call model serializes UUIDs as16-byte data, not an XPC UUID
object. Its native factories can consume serialized call dictionaries. Inspection
also identified its actual CallState names, legacy flag producer and required
model keys. Those flags carry state, direction, technology and other policies;
QMI state values are not interchangeable with their native encodings. This change
does not invoke an internal function by image offset, write a native CallRef
structure, fabricate its flags or replace a client method.

The service now has a queue-confined directory for UUIDs allocated to actually
observed VOICE call lifetimes. These are the independent service's call addresses,
not subscriber UUIDs or claims to pre-existing native CallInfo identity. Continuing
observations of the same session/card/call lifetime keep their address. A call ID
reused for another lifetime cannot resolve an old UUID. Missing, erroneous or
expired card/call observations clear mappings. Resolution and enumeration check
fresh real VOICE/UIM state and exact generations again.

VOICE snapshots now carry monotonically published observation numbers. The
controller connects the actual VOICE observer to the directory and coalesces
updates with one latest pending observation and at most one authoritative UIM
snapshot in flight. Delayed older delivery cannot repopulate the directory.
Start/reopen raises its session generation floor; stop clears the directory.
No number or subscriber contents are added to logs.

This source connects actual state observation to the future legacy frontend;
it does not activate a listener or expose call mutations. Native connection
authorization, original CallInfo flag/model serialization, replies, notification
routing, emergency and alternate call policy, and audio/media integration remain
unfinished. The legacy read category must not be treated as a blanket phone grant.

Compilation remains deferred until the complete migration source work is finished,
as requested. Only source/ABI inspection, metadata parsing and whitespace checks
ran. There is no current build candidate, device operation, install, boot, dial,
answer or hangup. Five old injection rules and eleven patch-site files remain.
The overall goal remains active and deployment remains held.
