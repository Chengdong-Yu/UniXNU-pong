# Modem subscription and network-registration control chain

261 device evidence: real slot1 USIM READY7, ICCID/IMSI present; native
ABM firmware paths stat0 and boot-ready; IPA/DPM/WDA ready. Physical
DMS ONLINE still returns DeviceNotReady52. NAS45/4f stop responding and
CommCenter rebuilds its radio context about every36seconds. Per-packet
NAS confirmation did not repair this. Registration/mobile IP remains
unavailable, separate from physical SIM detection and ring allocation.

Following the UniXNU baseband guide, preserve independent validation of
modem initialization, subscription, radio ONLINE, NAS registration/PS
attachment, WDS session and actual WAN packets. Add real UIM GetConfig3a
for selection/personalization/subscription-hold metadata. Retain actual
primary-GW index and selected application from validated CardStatus.
Only if the physical modem explicitly reports halt_subscription, the
actual primary-GW application is READY and native iOS still requests
ONLINE, send runtime UIM SubscriptionOK40. Record its actual result;
after success retry the existing real ONLINE command. No persistent SIM
write, PIN bypass, NV mutation, assumed registration or generated result.
An absent hold field stays unknown and does not authorize this command.

Add a bounded64-entry actual registration transaction ring: NAS, DMS
SetOperatingMode and UIM selection/config/subscription commands. Capture
accepted TX and physical RX header metadata plus actual QMI result only.
Dump on explicit modem-status snapshot, without identity/AID/TLV payload
or user traffic. This identifies the first silent operation and separates
request delivery from physical refusal and iOS response routing.

262 full arm64e kernel compiled with current source; native closure27/0.
Build/stage matching firmware namespace through native APFS write requests
over on-demand REC reads. No full-system backup and no reboot timers.
Device results remain to be recorded after the actual trial.

## Actual262 result

Fastboot temporary Sending2.790s/Booting10.175s OKAY. Four45second live
captures completed with USB. Committed315392 changed OS bytes, read254MiB
on demand, no backup. Physical GetConfig3a repeatedly reports a known
halt_subscription=0, so SubscriptionOK was correctly not executed. Actual
USIM transitions DETECTED1/PIN4/READY7; primary-GW index1 selects actual
application1. This rules out the proposed subscription-hold condition.

Registration wire snapshots now show actual NAS BindSubscription45:
primary clients return0, secondary clients return95/NoSubscription. After
several distinct QRTR client ports, first request5557 from local4119
returns5/ClientIdsExhausted; subsequent requests from that and new clients
receive no reply. DMS ONLINE still returns52. The physical NAS client
resource shortage is separate from the empty second subscription and
from the native radio-context reset loop. Mobile data remains unavailable.
