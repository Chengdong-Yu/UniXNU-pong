# Actual provisioned1x identity file source470

The independent UIM producer now reads EF_IMSI_M only from an explicitly
observed primary or secondary1x provisioning role. The original subscriber
field reader uses field3 for its ordinary IMSI decoder and field12 for its
1x decoder; these are separate from QMI application types and provisioning
roles. The source no longer needs to guess those namespaces or substitute
the selected GW identity for an unavailable1x identity.

A shared own application resolver follows the actual CardStatus provisioning
index onto the explicitly selected physical card. It requires the actual
READY application of the corresponding SIM/USIM or RUIM/CSIM family, retains
its real index/AID and rejects unassigned, wrong-slot, unavailable or
ambiguous caller input. No caller-supplied AID or arbitrary application index
is a target. The existing GW file addressing also uses this resolver, removing
the separate scalar/AID addressing path. ADF applications require an actual
AID; legacy directory addressing remains explicit.

The new1x path requests only transparent EF_IMSI_M6f22 and requires an
actually observed ten-byte extent. Legacy R-UIM uses MF/DF_CDMA; CSIM uses
the actual AID and MF/ADF. Protocol facts come from the primary
[UIM message schema](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/data/qmi-service-uim.json),
[session/application declarations](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/src/libqmi-glib/qmi-enums-uim.h),
[ARIB's unchanged publication of C.S0023-A3.0](https://www.arib.or.jp/english/html/overview/doc/Specification/ARIB_STD-T64-C.S0023-Av3.0.pdf)
and the primary
[CSIM file-path definition](https://android.googlesource.com/platform/prebuilts/fullsdk/sources/android-30/+/refs/heads/androidx-room-release/com/android/internal/telephony/uicc/CsimFileHandler.java).
No library implementation is copied or linked from those references.

The pinned UniXNU QcomBaseband UIM file bridge was also consulted for the
existing read-only file boundary. Its Apple BSP activation-state constants
do not establish actual1x identity or carrier authorization; this new source
does not borrow those constants as identity or readiness evidence.

The actual sequence is CardStatus, attributes, read, attributes again, read
again and a new post-read CardStatus command. Both attribute replies must
retain the exact observed binding and ten-byte file shape; both actual read
payloads must be equal. Every stage checks the same operation/card/channel,
complete selected context, explicit provisioning role, actual receipt order
and45-second oldest observation. Card/application/role/expiry/stop changes
revoke pending work. Two role operations coalesce independently under the
existing shared total16 private-reader waiters. There is no startup read,
PIN attempt, application selection, SIM write, reset or mutation retry.

The raw result preserves actual bytes, programming/class/address metadata,
application provenance, first read receipt and oldest source timestamp. An
unprogrammed file is a real observation and is distinct from an absent card
or failed read. Shared file decoding now independently checks the actual
OperationResult before accepting bytes, preserving real QMI/CardResult
failures and allocation errors instead of treating a partial negative reply
as data.

The selected original libCommCenterBase exports
subscriber::sDecode1xImsi(uint8_t const*,size_t). Native caller and callee
inspection establish its ten-byte input and ordinary24-byte libc++ string
return, so no opaque private object or image-offset call is needed. The own
helper resolves that exact original export/module on22G100 and validates a
confirmed actual programmed file, source age and returned decimal string.
It retains original native formatting and returns real failure/unknown state;
no own digit algorithm, fabricated subscriber identifier or activation value
is introduced. The helper is source only and was not executed during this work.

Actual1x/GW pairing into carrier matching, native activation/NV/personality
selection, parent Multimode eligibility, remaining carrier layers, emergency
APN and six-field call capability consumers still require integration.
Raw identity bytes/AIDs are not exposed on a new native endpoint or added
to logs, persistence or caches. The old combined process adapter remains
until the entire genuine replacement is ready. Full calling/SMS/data/service
ownership and remaining hardware/media migration remain unfinished.

Only source/ABI, Python AST, JSON/TOML, manifest/selection/retirement and
whitespace inspection run. Current source remains uncompiled/unlinked;
the independent service remains unactivated. There are still24 components,
three old injection rules/eight patch-site files and no current candidate.
All798 deleted uninstalled products stay absent. No test, native target
function, signature check, hash, compiler, linker, signing, phone operation,
installation or boot runs. Complete all source migration and the full
obsolete-path audit before building; installation/boot remain held.
