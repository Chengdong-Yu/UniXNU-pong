# Native firmware visibility and IPA5.1 consumer ownership

271 device result: actual MPSS fatal at ipa_hal.c:2934, IRQ_STTS0x1800
(TX_ERR11 and STEP_MODE12); all physical QRTR services removed. ABM persisted
`modem boot up failure [failed power on modem]`. This is not evidence that
Apple firmware is missing. The native current-boot reporter confirms both
standalone and personalized Mav24 Info.plist stat0, current-chosen namespace
mount result0, physical SIM capability1 and embedded-only0. On-demand REC
metadata reads found all19 original22G100 Mav24 members. Options.plist is
an original empty member; it must not be fabricated or treated as a missing
firmware payload. No whole-system capture or backup is performed.

Concrete board-source omissions, against NothingOSS SM8475 revision
c402fcdb3a1523d10b15ef1123bced45456f7592 ipa-utils.c/ipa_dp.c/ipahal-reg.c:

- IPA_5_1 APPS_WAN_CONS pipe23 belongs to TX_INSTANCE_DL1. Every native
  consumer initialization writes INIT_PROD_CFG at endpoint+0x68 despite
  its misleading name. Pong never wrote it, leaving the WAN on UL0.
  Explicitly program/read back LAN16 UL0 and WAN23 DL1 before GSI START,
  with the actual mapped resource group0. Keep unrelated Q6 endpoints.
- LAN GSI13 escape-only prefetch threshold is0. The9 in its native
  descriptor is the interface TLV/AOS budget, not its QoS threshold.
  Use0 and preserve WAN smart-prefetch threshold3, byte doorbells and
  actual allocation/start/completion ownership checks.
- Native resource-special configuration also initializes EXT second
  priority source index1. Program its documented index; the original
  HAL valid mask is0, so do not invent an enable bit. Clear only native
  main destination-special fields while keeping the documented source4.

Add one hardware snapshot only on a real modem failure, before PAS shutdown:
AP/Q6 IPA IRQ status, actual LAN/WAN TX instance and route, exception DMA
counts. Read only; no foreign interrupt clear, step-mode suppression or
fabricated recovery. Extend native namespace reporter to inspect actual
19-member package access and report missing/unreadable/empty payloads.

Audit boundaries: real-target GSI virtual mappings, interface TLV/AOS and
RX HPS resource setup are TZ-owned on physical hardware. The original
ipa_gsi_setup_reg() explicitly limits those writes to emulation. Do not
copy those writes to Pong or use IPA4.2/A740 electrical constants.

Native kernel and helper compilation, current PAC map/closure, incremental
APFS write installation and actual postboot modem/network results are
recorded separately below. Physical ONLINE/SIM READY by themselves do not
prove registration, packet attachment, WDS address assignment or data TX/RX.

Bounded physical-RFS inventory: all248 actual source members exist in the
installed native OS with their declared lengths, no missing or truncated
member found. No firmware payload hash or image readback comparison run.

Host build: final272 nativearm64e kernel returncode0, helper compiled and
signed. Device outcome remains pending until this exact candidate boots.

Deployment272: native PAC closure missing_unique0/mapping_complete; current
namespace and helper installed by actual native APFS write tracking,
421888 changed bytes and216MiB on-demand reads. Data/SystemOS preserved,
no system backup, hash or readback comparison. Postboot qualification pending.

272 actual result: Fastboot Sending2.687s/Booting10.131s OKAY. The CDC node
briefly appeared but disconnected before any bytes were collected. The
observer reported exit0 for a zero-byte capture; this is not a valid USB
or boot success result. macOS observed Qualcomm900e afterward; no Sahara
write/reset was sent because the device disappeared before the read-only
probe could open it. REC later reappeared on5038; saved pstore shows native
launchd, GPU rendering, physical SIM READY/ICCID/IMSI, then QRTR removal.
No XNU panic or MPSS reason printed after that removal. The new snapshot
read Q6 EE1 interrupt MMIO before printing; this was an unqualified foreign
register access and has been removed. Real crash reason is printed before
any remaining AP-only snapshot in273. Do not qualify272 as stable.
