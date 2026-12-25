# services524: retire kernel activation/provisioning substitutions

The kernel no longer converts PAS/modem readiness into Apple BSP activation,
provisioned4f/50 or SIM-accepted56/57 states. The activation subscription and its
indication producer are removed. Unsupported Apple BSP activation now reaches the
existing explicit native protocol error path; no successful subscription or empty
activation indication is fabricated.

Also removed the BSP carrier-file/configuration handlers that acknowledged
received bytes and completed transfers while retaining unchanged physical Pong
NV. They now return the same unsupported error. Physical modem firmware/NV/PAS
startup, actual QMUX/QRTR operation and real UIM/NAS/WDS/VOICE state are preserved.
This is not a replacement Apple activation, provisioning or carrier backend.

Removed the sole-purpose ICCID/IMSI cache, host-request/reply EF sniffing,
subscription notification and dedicated EF identity polling. Native/independent
clients can still issue actual UIM reads and receive their original results.
No subscriber contents are retained for a fabricated activation model.

`PongModemSim.h` now only observes actual CardStatus/application readiness and
performs its existing runtime primary-GW selection/subscription release. A real
application READY edge remains required. Native ONLINE intent and physical hold
inputs remain gates. An accepted mutation is attempted once per actual
application lifecycle; loss of its ACK cannot authorize an automatic repeated
write. Actual reply errors/timeouts remain errors. Transaction IDs do not wrap.
No PIN/unlock, persistent SIM write, NV change or fabricated READY is added.

Source/lexical/whitespace auditing only: no compilation, modem operation, native
function execution, installation or boot. Native Apple boot-profile/Sahara
compatibility, AMFI policy and final namespace/boot audit remain under review.
IMS feature adaptation remains paused. This stage does not prove cellular
functionality or complete the broader cleanup/clean-install/boot objective.
