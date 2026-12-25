# SIM insertion, IPA exception reception and native offline responses

270 fixed native RFS opens:12reads/4writes,8/3completed and643232/6actual
bytes; physical modem initializationREADY2 and ONLINE0. Do not regress
that path. After SIM insertion the actual modem failed, which also made
the native cellular page unavailable. Paired diagnostics confirms PAS,
SMP2P and QRTR offline. Current owner stage-8, slave107, all servicesgone.
Actual pstore reason: ipa_hal.c2934 unexpected IPA IRQ_STTS0x1800.
Original Pong IPA definitions identify TX_ERR11 and STEP_MODE12. The uC
enters step mode on hardware error. Do not mask/clear foreign interrupts
or suppress the genuine modem assertion to pretend networking works.

Actual implementation gaps against NothingOSS IPA5.1 setup_apps_pipes:
AP command14 already names LANconsumer16, but the AP LAN RX channel13 was
never allocated and the global exception/default route remained at reset.
Add actual exclusive EE0 event3/channel13/TRE/ring/buffer ownership, using
an unused64KiBregion of the existing1MiBDMAarena. Initialize native LAN
header2 and4bytealignment, post actual RX buffers, then route normal and
fragment exceptions to the real LANconsumer16 before INIT_DRIVER. Poll
actual completion records, validate endpoint/result/bounds/ownership and
recycle only completed buffers. Exception/status DMA counts are separate
from PDP packets and are not delivered as invented network traffic.

Correct WAN RX header interpretation: QMAP is big-endian, padding offset0
and pad alignment2 at bits10. Metadata mask belongs at endpoint+0x18;
endpoint+0x1c is the metadata value. Keep all actual WDA/endpoint/fence
requirements. No consumer/ring/resource is claimed without real allocation
and readback. Failed DMA retains its resources and revokes link readiness.

Native channel-open during an offline modem formerly returned the same
ExclusiveAccess as a live busy channel. Return Offline for a real link
failure and complete pending async reads with Offline, preserving Aborted
for an ordinary client close. This prevents indefinite native acquisition
retries while retaining actual errors. ModemReady excludes its fatal bit.

Compile final source arm64e, derive current native PAC bindings and stage
matching namespace through native APFS changed-block writes. No backup,
factory NV write, repeated capture loop or reboot timer. One short actual
functional check, then leave the phone running. Insertion stability, native
cellular page, registration/PS attachment/WDS/mobiletraffic remain to be
qualified; working RF/ONLINE alone is not full mobile-data success.
