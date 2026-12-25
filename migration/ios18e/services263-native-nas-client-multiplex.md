# Native NAS client capacity and modem registration

262's actual wire log identifies NAS ClientIdsExhausted5 followed by
silent requests as native22G100 creates logical clients for its modules
and both subscriptions. One physical QRTR port per native client consumes
the modem's NAS control-point pool. NoSubscription95 for the empty second
subscription is a distinct real response, not a reason to invent a SIM.

PongNasMultiplexer separates native logical clients from two actual NAS
QRTR control points, one per physical subscription. Every request gets a
unique bounded wire transaction; actual response endpoint/message/token
selects the original owner, CID and transaction. Actual indications fan
out only to current clients of that subscription. Registration booleans
defined by the public NAS schema are aggregated; structured/unknown TLVs
remain unchanged. Serialize binding/registration mutations until their
real response so a query cannot race a subscription/report-policy change.

Only a successful physical response commits indication selections. A
failed physical subscription bind retains its true error until a new bind
and cannot expose the default other-card context. Closing a virtual client
revokes reply ownership; the last user releases the real QRTR client.
Wire transaction numbering survives a local generation change. Pending
state is discarded only on actual DEL_CLIENT acceptance or link teardown.
No timeout credits, made-up success, radio state, operator, IP or packets.

Retry still-current native ONLINE intent once on an actual SIM READY
edge, since the original request may precede physical card initialization.
Do not override later flight/offline intent. Existing physical PAS/IPA,
UIM selection, native ABM paths and WDS/WAN gates remain authoritative.
Include the actual DMS operating-mode/NAS binding request enum in bounded
wire diagnostics; other request/TLV/subscriber contents stay private.

Compile current arm64e kernel and fresh bindings, stage matching namespace
using on-demand native APFS writes only, temporarily boot and capture real
NAS/DMS/SIM/WDS traffic. Registration and mobile data require actual device
evidence; a build or allocated rings alone does not qualify either.

## Actual263 device result

Final source kernel compiled returncode0; every changed object is newer
than its final source/header. Native closure27/0; changedOS331776bytes
committed after245MiB on-demand reads, no backup. Temporary Fastboot
Sending2.752s/Booting10.179s OKAY, four45second captures completed.
Actual NAS broker16logical/2physical,49accepted/49physicalresponses,
0pending/0orphaned,3actualindications. No ClientIdsExhausted in this
trial's NAS snapshots. Previously silent signal requests now return the
actual InformationUnavailable74, primary bindings0 and empty secondary
NoSubscription95. Physical GetServingSystem24 now replies registration0,
CS2/PS2unknown. NAS control progress is restored; registration is not.
DMS remainsOFFLINE3 and explicit ONLINE after stableNAS stillreturns52.
WANconfiguredready but TX/RX0. No mobile data success claimed.
