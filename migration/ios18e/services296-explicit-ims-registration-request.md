# Explicit physical IMS/VoLTE request with readiness gates

The user reinserted the SIM after removing it and requests real IMS
registration. Preserve persistent native island and pending microphone/
receiver integration, qualified cellular data, physical controls and
brightness telemetry queue repair. Full goal remains active.

Native modem reads already report voice-enabled1 and registration-enabled1
but IMS registration0. A preference bit is not an IMS registration request.
Add an explicit boot-selected pong_ims=1 operation through the real bound
IMS settings endpoint: public SetServicesEnabled0x8f, only TLV10 VoLTE1 and
TLV18 IMS-service1. Do not rewrite carrier profiles, SIP credentials,
Wi-Fi calling, RCS or SMS/UT choices. Only send after the actual SIM app
READY, physical DMS ONLINE0, NAS registered1 and PS attached1. Require a
matched real QMI ACK, then requery actual registration and service state.
Do not advertise registered/available from the SET response.

Bound retries of this setting operation and keep physical failures,
including the numeric IMS registration reason when present. No simulated
carrier reply or subscriber content is logged. The actual AP DCM endpoint
remains honest about its missing IMS PDP/WDS ownership. A separate native
IMS bearer is required; ordinary Internet IP must never be substituted.

The current295 candidate first qualifies actual TX clock/codec status and
new DCM control requests with the reinserted SIM.296 includes the explicit
request above; build/closure/deployment and device outcomes follow.
No backup, Data reset, benchmark, PR/push or automatic reboot timer.

Actual295: modem subscribed to the real AP DCM endpoint (one client) and
requested IMS PDP activation. Initial implementation returned52 honestly
because it did not own a separate IMS bearer. Complete the bounded actual
WDS activation state machine using the request's APN/family/profile and
sequence/instance: primary-subscription bind, IP family, embedded4/1 mux5,
StartNetwork and GetCurrentSettings. Only after the real nonzero WDS
handle and actual assigned address return, ACK and indicate the original
DCM request with that real address. Never substitute Internet mux1/IP.
Keep native QMUX clients and their established WAN contexts unchanged.
A distinct owned QRTR port0x153 holds this IMS WDS control point. Retain
modem errors and bounded timeouts. IMS signaling/data ownership and full
native voice/RTP/audio remain separate from an activation ACK.

Pong's SWR controller is older than the Sheng v2 path.295's actual codec
status failed stage7 with EPROTONOSUPPORT; speaker remained functional.
Add the exact original SM8475 v1.7 CPU1 FIFO/IRQ register layout as a
separate branch, retaining unknown-version refusal. Never apply v2 FIFO
addresses to v1.7 hardware. Publish actual master version for diagnosis.

Finalsource build incorporates native protocol-specific queueReply naming
(no collision with XNU queue.h), bounded pending retransmission handling,
nonzero real address validation and the explicit enable request. IMS PDP
activation cannot report success before the actual assigned address. The
separate reserved mux5 is not an iOS Internet interface; native voice
signaling/RTP and complete host packet/socket ownership remain separate
qualification requirements. Preserve those limits when reporting results.
The final codec branch uses SM8475's original v1.7 CPU1 FIFO addresses;
unknown master versions still fail rather than using mismatched registers.

Host finalsource296 kernel compiled successfully. Matching PAC closure
has27 components and0 unresolved targets; boot includes pong_ims=1 with
both ordinary/panic reboot timers disabled. No audio endpoint is published
from unqualified codec state. Qualified persistent294 island and latest293
brightness/volume repairs remain installed; this kernel update modifies
only the current candidate's required preboot namespace on demand.
