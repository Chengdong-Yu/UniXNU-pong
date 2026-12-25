# Native held call operations464

The independent service now routes original HoldActive, ResumeHeld and Swap
requests through real VOICE management operations. Native UUID intent,
authorization, actual target lifetime, complete current call cohort and
transport receive-order admission all participate before the modem write.
Original call status remains driven by later real observations. The old
combined call adapter remains until its complete replacement is ready.

Original CoreTelephony inspection establishes the exact dictionaries: request
name plus a16-byte native call UUID. Hold uses the original one-way transport;
Resume and Swap use request/reply dictionaries with their respective original
boolean keys. Their native dispatch category is6. The selected server routes
them through its same hold/unhold controller path. The own parser admits only
those reviewed fields and retains the existing actual phone/SPI or original
boolean call-grant policy. Missing target, extra source/policy fields and
unrecognized modes cannot become an implicit all-call action.

The actual wire operations are distinct: ManageCalls31 for observed3GPP voice
and ManageIPCalls4e for an observed LTE IP call. Both provide the documented
hold-active/accept-held action3 in TLV1. The original selected QMI driver and
formatter were inspected, together with the primary
[libqmi ManageCalls schema](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/data/qmi-service-voice.json),
its
[service-action enum](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/src/libqmi-glib/qmi-enums-voice.h)
and original
[Gobi IP management declarations](https://chromium.googlesource.com/chromiumos/third_party/libqmi/+/master/gobi-api/GobiAPI_2013-07-31-1347/GobiConnectionMgmt/GobiConnectionMgmtAPIStructs.h).
Only protocol facts are used; no implementation is copied or linked.

Action3 has whole-cohort effects. The own planner therefore requires a fresh
actual known call list/receive sequence and the exact target ID/lifetime.
Every live member must be an ordinary non-conference voice call of the same
actual family, active or held, with at most one active and one held member.
Hold requires its actual active target with no other held member. Resume
requires its actual held target; a separately observed active member is the
other half of the explicit resume/swap operation. Swap requires one actual
active and one actual held member. Observed GSM/UMTS/LTE voice selects the
3GPP operation; an observed LTE IP call selects the IP operation. CDMA flash,
unknown/other modes, waiting, emergency, conference, mixed-family and larger
cohorts require their own full policy and remain errors in this path.

The session checks the actual current card, target session/card lifetime and
whole-cohort plan again immediately before queueing the write. The existing
same-client receive-sequence fence plus authoritative owned UIM dependency
checks run on the actual driver submission queue. A newer VOICE/UIM frame
invalidates that queued admission. No in-memory held/active state is written
optimistically, and no failed or ambiguous command is retried.

Management ACKs do not share Dial/Answer/End's mandatory response-call-ID
layout. The CS ACK needs no invented ID. An optional IP response CallID is
validated against the actual target when supplied. The session then requests
new state after any current in-flight query, preserving actual ACK acceptance
separately from observed effect. Its heldEffectObserved value is set only from
the actual post-command cohort: each same-lifetime member must have the
expected active/held transition, with no extra live member or changed family/
conference identity. A failed or missing observation remains unknown/error.
The original Resume/Swap booleans acknowledge actual accepted submission,
matching their native local-admission meaning; they do not assert media or
network state completion. Existing native state/cause events report actual
subsequent state.

Actual negative31/4e replies now use the same independently checked failure
proof as ordinary commands. Their optional failure-cause fields remain
message-specific:31 uses10 and4e uses11, each an exact16-bit value. They are
retained separately from Dial's originate-end field and ordinary native Dial
classification. The controller's existing rejection path requires a new
post-reply VOICE/UIM/native cohort and the original targeted UUID before
queuing ControlFailure6/public159. Management failure cannot borrow the
no-CallInfo Dial branch. Host timeout/I/O errors retain unknown acceptance.

This stage keeps native operation intent, raw QMI management namespace,
actual rejection detail, ACK and observed effect distinct. Conference,
call-waiting answer, multi-party/carrier/emergency/source/relay policy, broader
IP/NR/WLAN/CDMA handling, alternate/full event registration and complete
call/audio/media behavior remain required. Full carrier/native capability
consumers, SMS/data, coherent ownership, remaining hardware and obsolete-path
retirement also remain unfinished. No complete goal claim follows from this
additional operation path.

No new native endpoint, job, notification class, value log, persistent cache,
filesystem/SIM/radio-setting mutation or original-process modification is
introduced. Only bounded source/ABI, Python AST, JSON/TOML, selection/retirement
and whitespace inspection run. All current source remains uncompiled/unlinked;
no target function, signature verification, image hash, test, compiler, linker,
signing, phone operation, installation or boot is executed. Component count
stays24; three old injection rules/eight patch-site files remain. All798
deleted uninstalled builds stay absent, with no current candidate. Complete
all source migration and full obsolete-path audit before building; retain the
installation/boot hold for later explicit user authorization.
