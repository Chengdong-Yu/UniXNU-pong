# Actual GSI3.0 event producer shadow

249 proves the command is consumed (real RP=WP=0x20000010), while no event
is returned. Native PDP software devices register and the requested MP3
is now actually copied over paired USB AFC to Data. Preserve those fixes.

Pong's actual Android DT selects `qcom,ipa-gpi-event-rp-ddr`. NothingOSS
`ipa_dp.c::ipa_gsi_setup_event_ring` allocates a real DMA update slot and
programs it in event context12/13. The earlier Pong path left these0 and
relied exclusively on the MMIO context read pointer.

Use an exclusive cache-line-separated slot inside the already owned
SID5c0 arena at IOVA0x20018000. Initialize it to this actual event-ring
base, hand ownership to GSI with cache maintenance, and read its actual
device-updated pointer with maintenance and full extent/alignment checks.
Keep the real event record's channel/TRE/result validation before retiring
the payload. No synthetic advancement or timeout completion is allowed.

Match the original command ring's count1 and16cycles/32kHz moderation
instead of leaving both fields0. Keep the actual GSI3.0 byte doorbell,
QoS, pre-MPSS resource tables and secure global ownership.

The full SIM bridge audit also found upstream's card-status capability
vector missing from the Pong path. For successful UIM card-status replies
and physical status indications, append a missing nativeTLV0x21 with the
board's two physical/non-Tape capability bytes. Never replace an existing
physical capability TLV, alter card/PIN/application/AID/identity contents,
or invent an eUICC/EID/CSN. Update only the true wire lengths. Native
slot initialization needs both the physical card result and its capability
description; the latter must not be mistaken for a ready card or radio.

The final250 kernel and boot-final are rebuilt after this adaptation.
The unbooted preliminary250 boot-profile is retired.

Bound repeated unsupported generic PDP ioctl logs to the first occurrence
of each actual command, retaining the same real error. Once the requested
USB transfer is proven, remove the unused boot-copy job/OS seed from the
next OS update; preserve the actual Data MP3 and default ringtone.

These are completion-path changes. INIT_DRIVER/INIT_COMPLETE, full WAN
DMA and actual cellular IP traffic still require their own qualification.
Preserve source main1918c22/available component sync, native22G100 arm64e
and all working Pong board functions. Changed OS bands only, no ordinary
or panic reboot timer, PR/push, benchmark or image verification.
