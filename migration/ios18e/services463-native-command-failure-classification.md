# Native command failure classification463

The independent service now revalidates the actual negative VOICE command body
before creating a rejection proof. It retains the selected original ordinary
Dial CSI classification and the message-scoped originate-end observation.
No-call control-failure delivery consumes that actual native classification
through the original legacy grouping, rather than supplying an unconditional
generic code inside the event codec.

The original normal Dial handler interprets its actual QMI response error
independently of supplementary-service FailureCause fields. Inspection of the
selected handler establishes its specific35/91/102/106 cases and native
36/41/35/37 results, with the original generic native failure for other
observed errors. The selected native CSI name table identifies these as
PIN-required, number-not-allowed, SIM-not-inserted and PUK-required conditions.
This is interpretation of an actual modem refusal in the permitted own
service; it does not call private executable offsets, alter the original
handler or invent a positive capability/activation state.

The original16-bit FailureCause decoder is also present, but its inspected
callers belong to operation-specific USSD and supplementary-service response
paths. It is not a universal negative-Dial payload. Primary original Gobi
declarations separately describe Dial's optional originate-end reason at14,
ManageCalls failure cause at10 and other response-specific fields. The
[original structure declarations](https://chromium.googlesource.com/chromiumos/third_party/libqmi/+/master/gobi-api/GobiAPI_2013-07-31-1347/GobiConnectionMgmt/GobiConnectionMgmtAPIStructs.h)
and
[16-bit enum declarations](https://chromium.googlesource.com/chromiumos/third_party/libqmi/+/master/gobi-api/GobiAPI_2013-07-31-1347/GobiConnectionMgmt/GobiConnectionMgmtAPIEnums.h)
are retained as protocol-fact evidence. No implementation is copied or linked.
Supplementary-service policy remains required before those fields can drive
their corresponding native operations.

The own decoder admits only20..22 actual reply messages from service9 with
actual client/transaction/channel/receive-sequence and a fresh transport
receipt. It bounds the complete TLV stream, rejects duplicate/truncated fields,
requires an exact negative operation-result record and preserves the actual
nonzero remote error. A successful result is not a refusal; contradictory
status/error bytes remain a protocol error. For Dial20 alone an optional14
must have the exact two-byte extent. Unknown raw reason values, including
zero, remain raw observations and do not become a call-list reason or native
success. Other message namespaces do not inherit Dial's field interpretation.

The VOICE session compares the independently decoded error with its actual
transport error and retains original reply/session/card provenance. Invalid
or stale detail cannot produce a rejection proof or an inferred failure
event. The actual remote operation error is still preserved, with a separate
detail error when needed. Timeouts and I/O failures retain unknown acceptance
and cannot enter either the negative-body or native classification path.

The no-CallInfo event owner now requires an actual Dial classification in its
proof. It applies the original legacy CSI grouping: invalid-number-format31
maps to2, call-rejected32 maps to3, and other actual nonzero CSI errors map to
generic1. These inputs are native CSI errors, not numerically reused QMI,
POSIX or raw originate-end values. The current inspected ordinary-Dial cases
produce their corresponding generic legacy group; the source does not claim
that they establish every specialized CSI31/32 producer.

The resulting native group travels as an internal per-message value through
the existing bounded queue. The original event codec accepts1..3 only for
the no-CallInfo ControlFailure branch. Missing classification, zero, an
unrelated event or a call-row payload with an extra code is rejected. The
actual framework key is used at final encoding. No native call UUID/state is
invented, and public/private authorization, redaction, exact unsubscribe,
actual source age, consumed cohort and send/barrier handling remain in force.

This replaces the prior codec's unconditional generic constant and the prior
session's error-domain-only proof construction. Original raw cause, ordinary
native CSI error and legacy error group stay distinct. Full supplementary,
emergency, alternate/source/concurrent/multicall/media policy, carrier/native
capability consumers, SMS/data/service ownership, hardware and complete
obsolete-path retirement remain required. No old shared injection adapter is
retired prematurely by this source stage.

Only bounded source/ABI, Python AST, JSON/TOML, selection/retirement and
whitespace inspection run. All current source remains uncompiled/unlinked.
No native target function, signature verification, image hash, test, compiler,
linker, signing, phone operation, installation or boot is executed. Component
count stays24; three old injection rules and eight patch-site files remain.
All798 deleted uninstalled build files stay absent, with no current candidate.
Complete all migration source and the full obsolete-path audit before
building; installation and boot remain held for later explicit user
authorization.
