# Native call control failures462

The independent service now delivers original ControlFailure event6 and its
public subscription159 for actual matched negative modem replies to the
implemented ordinary Dial, targeted Answer and targeted End operations. A
timeout, driver failure, local validation error or ambiguous acceptance cannot
create that rejection proof or an invented modem-failure event. The existing
request result remains an error, without automatic retry or optimistic state.

Original native inspection establishes two legacy payload branches. With a
valid native CallInfo the producer supplies kCTCallProcessing, letting the
client's existing factory create/update its own call. Without a CallInfo it
supplies the framework's kCTCallControlErrorCode key with a signed native code,
then emits event6 through the original generic envelope. Its generic error
code is1; the specific native CSI31/32 branches use separate codes. The own
no-call branch uses the actual original framework key and generic1, preserving
the actual raw QMI rejection internally. It does not relabel QMI/POSIX numbers
as native specialized error codes or invent a rejected Dial's call UUID.

The VOICE producer captures proof only from a matched negative QMI reply with
actual service/client/message/transaction, receive sequence/time and current
owned channel/session/card generation. The actual remote error is retained.
Transport failures preserve unknown acceptance and have no proof. The native
request's exact operation and live authorization are checked before using a
proof. The proof's command and remote error must match that actual completion.

After rejection, the controller requests a new actual call-list query. It must
not join an older in-flight query; the existing after-current-query mechanism
is now available through the owned VOICE API for this purpose. The resulting
actual receive sequence must follow the negative reply. The controller then
rechecks authoritative current UIM state, the same session/card/channel,
operation grant and actual source-qualified native model. That new model is
published through the existing bounded native event owner first.

A targeted rejected operation must still resolve its original native UUID to
the actual current call row. A missing target does not become a different call
or no-call success. Rejected ordinary Dial uses the no-CallInfo branch only
when the new actual native list has no calls. A concurrent unrelated call is
not correlated to that failed Dial. Full concurrent/source/emergency policy
remains required; unsupported or changed conditions return errors.

The event owner admits at most16 failure publications before queue submission
and owns a checked copy of any actual call row. On its queue it requires the
same consumed native observation, a successfully validated current cohort,
fresh source and still-live operation authorization. A gap, invalid list or
expired cohort cannot supply a positive failure-publication context. Each
queued failure retains the older of the actual negative-reply and native-model
source receipts. No later list or policy query renews that age.

Private6 delivery requires live SPI; public159 follows the original base-to-
public registration route and actual RunningBoard application policy. Both
wire event keys remain base6. The existing per-peer queue, send/barrier,
source-age, blocked-send and unsubscribe handling apply. Public call rows
blank number/name regardless of SPI. The no-call payload contains no number,
call state or invented object. Event-publication completion acknowledges local
admission only; it does not claim native client receipt, modem recovery or media.

The original modern REST CallControlFailure schema is different: its action,
action IDs and transaction fields are not the legacy event payload. This source
does not pass a guessed REST model to legacy clients. Specific native error
classification, radio/call source, relay/screening/emergency/multicall and
alternate104/public161 events, registration-all/masks and complete native
call/media policy remain unfinished. Existing Cause7/private/public160 now
coexists with this actual operation-failure path without changing its source.

No new native endpoint, job, notification class, value log, persistent cache,
filesystem/SIM/radio mutation or original-process modification is introduced.
All source remains uncompiled/unlinked. Only bounded source/ABI, Python AST,
JSON/TOML, selection/retirement and whitespace inspection run. No native target
function, signature verification, image hash, test, compiler, linker, signing,
phone operation, installation or boot is executed. Component count stays24;
three old injection rules and eight patch-site files remain. All798 deleted
uninstalled build files stay absent, with no current candidate. Complete the
whole source migration and full obsolete-path audit before building. Keep
installation and boot held for later explicit user authorization.
