# Native voice end reasons460

The independent VOICE producer now retains actual per-call end reasons and the
selected original QMI-to-CSI error semantics. These observations participate in
the actual owned call snapshot and lifetime, including source receipt, expiry,
failure and numeric-ID reuse. No missing reason is converted into a successful
normal release, and the old call adapters are not retired by this intermediate
input alone.

The public libqmi VOICE schema describes the existing call/number fields but
does not define the complete end-reason list. Primary Qualcomm Gobi declarations
in the ChromiumOS source archive establish the two distinct TLV numbers:
14 for AllCallStatus indications and18 for GetAllCallInfo replies. Each list has
a byte count followed by call-ID/u16-reason entries. The corresponding original
selected22G100 decoder independently confirms the one-byte count and three-byte
wire entry, and its actual indication handler consumes14. The schema facts come
from the original
[Gobi structure declarations](https://chromium.googlesource.com/chromiumos/third_party/libqmi/+/master/gobi-api/GobiAPI_2013-07-31-1347/GobiConnectionMgmt/GobiConnectionMgmtAPIStructs.h)
and16-bit
[end-reason enum declarations](https://chromium.googlesource.com/chromiumos/third_party/libqmi/+/master/gobi-api/GobiAPI_2013-07-31-1347/GobiConnectionMgmt/GobiConnectionMgmtAPIEnums.h).
No implementation from those sources is copied or linked.

The own parser requires exact bounded extent, at most32 entries, unique IDs and
an actual matching call record. Duplicate/orphan entries, truncated/trailing
bytes and missing actual receive-sequence/time are errors. Raw16-bit values are
retained, including zero and future unrecognized values. Zero is the actual
offline reason in this namespace; it is not a protocol success bit. No model,
carrier assumption or observed call disappearance creates an end reason.

Original native inspection establishes a separate scalar conversion from those
baseband reason values to CSI errors. The own selected22G100 conversion preserves
its actual cases and generic-failure behavior while retaining the raw reason
separately. This is ordinary error interpretation inside the permitted independent
service. It neither calls a private image offset nor patches another process.
An actual ended call and allocated lifetime, fresh reason receipt and receive
sequence are required before a native error observation is produced. Missing
or stale input returns an error. Unrecognized observed raw values follow the
original generic CSI failure; they do not become no-error success.

The actual VOICE session assigns the call lifetime before conversion. A later
real list may omit the optional reason; the producer retains its earlier value
only for that same lifetime, while its original15-second receipt stays fresh
and precedes the current actual receive sequence. No timestamp is renewed by
the subsequent list. A newly observed call reusing the modem ID cannot inherit
the ended call's evidence. Lifetime allocation also now refuses counter wrap.
Stop, invalid source, unknown list and existing call/session/card revocation
clear the owning state through the established producer lifecycle.

Each ended-call observation carries the original raw reason, converted CSI
error, receipt and receive sequence, with a separate conversion failure when
needed. Inspection of the original CallRef factory establishes its actual cause
input: bits8..15 of kCallFlags are extracted into the call object's numeric
cause. The accessors return that CSI code and group some codes into descriptive
strings. The own native call-model producer now supplies those exact flag bits
from the same ended lifetime's actual converted evidence. It checks raw/native
receipt and sequence consistency again before constructing the existing native
list/status row. The original client's own factory performs the update. No
extra invented field, original memory write or client setter is used.
The model's actual source receipt is the oldest required list/end-reason input;
the controller passes it to the existing bounded event owner. Repeated lists
therefore cannot prolong a queued reason's source-age allowance either.

An ended call without fresh actual reason evidence cannot produce a successful
native call row with an implicit no-error cause. That model read returns its
missing/stale/conversion error and the existing event owner withdraws dependent
observers. Valid real reason changes travel through the already connected
native status/list flag path. The distinct CauseCode7/public160 and
ControlFailure6/public159 domains still need exact native field/authorization/
ordering work; this source does not send either event from an assumed payload.
Existing status, alerting, subtype and identity paths retain their real producers.

Further source inspection found the original QMI handler's fallback when an end
indication omits reasons. The owned producer deliberately preserves that missing
fact as unknown under the user's requirement against invented hardware success.
No normal-release record, remote-hangup classification, media success or generic
disconnection is inferred from omission. Complete call failure/cause/emergency/
multicall/audio policy and the full native endpoint set remain migration work.

No native wire class, endpoint, job, notification, value log, persistent cache,
filesystem/SIM/radio mutation or original-process modification is added. The
future component recipe records the new actual input but has not run. All
current source remains uncompiled/unlinked. Only bounded source/ABI, Python AST,
JSON/TOML, selection/retirement and whitespace inspection run; no target function,
signature verification, hash, test, compiler, linker, signing, phone operation,
installation or boot is executed. Component count stays24; three old injection
rules and eight patch-site files remain. All798 deleted uninstalled build files
stay absent, with no current candidate. Finish all migration source and the
full obsolete-path audit before building. Installation and boot remain held
for the user's later explicit instruction.
