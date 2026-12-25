# Native voice backend source429

The independent service now contains source for a separate VOICE client on the
shared native QMUX broker. It takes an explicit VOICE subscription binding,
independent of NAS/IMS binding and physical/native slots. The actual bind must
succeed before call-event registration and call-list reads. The controller
includes this consumer in startup, stop and explicit shared-channel reopening;
its native call frontend and media integration remain incomplete.

The reviewed binding is VOICE message0x44 with a one-byte subscription in TLV1,
primary0/secondary1/tertiary2. The primary Qualcomm Gobi source specifies the
[message identifier](https://chromium.googlesource.com/chromiumos/third_party/libqmi/+/master/gobi-api/GobiAPI_2013-07-31-1347/Core/QMIEnum.h),
[request fields](https://chromium.googlesource.com/chromiumos/third_party/libqmi/+/master/gobi-api/GobiAPI_2013-07-31-1347/GobiConnectionMgmt/GobiConnectionMgmtAPIStructs.h)
and [subscription/call enums](https://chromium.googlesource.com/chromiumos/third_party/libqmi/+/master/gobi-api/GobiAPI_2013-07-31-1347/GobiConnectionMgmt/GobiConnectionMgmtAPIEnums.h).
Call-list queries/events and basic commands follow the primary
[libqmi VOICE schema](https://github.com/linux-mobile-broadband/libqmi/blob/main/data/qmi-service-voice.json).

The parser bounds complete unique TLVs and call arrays and distinguishes an
actual empty list from absent/unknown state. It preserves physical call enums,
including the IP call type and raw mode, without rewriting them as GSM or CS.
VOICE mode values have their own namespace; NAS LTE RAT8 must not be used to
interpret VOICE mode8. Remote numbers are kept
only for allowed/payphone presentation, never logged. Observed call handles carry
session, card and call lifetime identifiers so a reused call ID cannot authorize
an operation against a different observed call.

The source implements explicit Dial, Answer and End operations, with one admitted
mutation and16 bounded query waiters. Dial's automatic type0 is not relabeled as
a forced CS bearer; IP voice uses actual type2. The mutation path checks real
card and current call-list evidence; outgoing calls require observed registration
and attachment, and explicit IP voice additionally checks actual fresh IMS voice
registration/service/configuration. Targeted operations recheck the exact call
handle and authoritative card after asynchronous prerequisites. Native phone
authorization, emergency/alternate dialing policy and original client intent
must still be supplied by the future native/legacy frontend before invoking
these APIs. No frontend or command invocation is selected here.

Actual command acceptance remains distinct from call state or media readiness.
QMI refusal is recorded as refusal; timeout/transport failure leaves acceptance
unknown and is never automatically repeated. An accepted result is followed by
a new call-list read rather than a query submitted before the command. Another
mutation remains blocked until a successful actual query submitted after that
command boundary resolves the uncertainty. A delayed pre-command query or event
receive timestamp alone cannot release that guard. Stop or card failure preserves an already received command result while
withdrawing state. No ACK manufactures a conversation, alerting or audio result.

Current source is unbuilt. The first partial build compiled object files but
failed during archive creation because the volume was full; later source changes
were not covered by that result. The subsequent build was interrupted when the
user requested completing migration before building. No final compile/link or
runtime success is claimed for these changes.

The user's new workflow is recorded in AGENTS.md: continue source migration,
then build after migration is complete. Historical uninstalled build products
from403 through429 were deleted; actual deployment/rollback material, essential
source/compiler/firmware inputs and the selected Rust link archive remain.
Historical receipts describe past results and do not imply a current installable
candidate. No replacement candidate is currently retained.

Five original injection rules and eleven patch-site source files remain. Native
legacy call IPC, original call models/events, audio/media, SMS/data and other
required service contracts remain unfinished before the old adapters can be
retired. There was no device operation, installation, boot, dial, answer or hangup.
No tests, benchmarks, image verification/readback or backup ran. The full goal
remains active; installation and boot remain held until later explicit approval.
