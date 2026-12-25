# Native shared QMI broker423

The independent cellular controller now owns one native QMUX broker. IMS uses
its own actual UIM/IMS/IMSA logical clients on that channel; stopping this
component releases those clients rather than closing future NAS/call/SMS/data
consumers' transport. The previous private-channel constructor and service-wide
default-client request API are removed from the component sources.

A client token contains its service, CID, connection generation and a unique
allocation identifier. Actual native CTL allocation responses produce these
tokens. Request admission checks the full token and its consumer, and response
delivery checks current ownership again. Service indications route only to the
matching owner. Queued old IMS indications also check the session's current
CID, so an earlier client cannot publish into a later session on a shared
connection. Sharing a channel does not establish a subscription binding; each
service must still send and confirm its own reviewed bind operation.

Release revokes local admission and cancels only the selected client's pending
transactions. It sends CTL ReleaseCID and validates the real result and echoed
service/CID before removing ownership. A refusal, malformed response or timeout
leaves that client quarantined until channel close. Detached consumers release
their own clients, and late allocation results for canceled consumers are
released. The wire layouts follow the primary
[libqmi CTL schema](https://github.com/linux-mobile-broadband/libqmi/blob/main/data/qmi-service-ctl.json)
and the selected UniXNU native QRTR/QMUX provider's actual resource contract.
Allocation and release describe logical resources, not radio readiness.

Transaction counters are per service/CID and never reused in an open channel.
Even after release, a recycled CID is rejected and this owned channel is closed:
indications have no allocation epoch with which to distinguish an old owner.
This withdraws observations and reports resource exhaustion without resetting
the physical modem. Malformed successful allocation likewise closes the owned
channel instead of continuing with an ambiguous resource identity. Old tokens
cannot address a new connection or allocation.

The broker bounds consumers at16 and allocated/quarantined/pending clients at64.
The existing64 pending transactions, eight unresolved read leases and actual
completion-buffer lifetime remain enforced. Consumer registration is bounded
local bookkeeping; callbacks and request work use private serial queues.

Open completion carries the exact observed generation captured on the native
transport queue. A later failure cannot be hidden by reading a newer global
counter after queue handoff. A real channel failure or CTL revoke/sync withdraws
its consumers' state. Controller reopening now waits for the actual
IOServiceClose result and preserves a close error instead of starting anyway.
Read buffers still remain alive through their actual completion/abort callbacks;
successful local close does not imply modem, call, media or data success.

All eight components compile, and the framework-linked arm64e library links and
signs. No device was opened by the builder, and the controller/listener remains
unactivated. No launch job, main program, native service-port handoff or runtime
package selects it. Full subscription/card identity, independent card lifecycle,
native/legacy call/SMS/data operations and remaining permissions remain pending.

Five original injection rules and eleven patch-site source files remain. This
removes the superseded private transport ownership inside the new service,
and does not claim retirement of an original-process adapter. Kernel416 and the
complete protocol4 Metal bundle412 remain unchanged. No installation, boot,
test suite, benchmark, image verification/readback or full backup ran. The full
migration goal remains incomplete and deployment remains held.
