# Native IPA5.1 SRAM guards and RX block completion

273 remains an actual modem failure, not working cellular data. The
271/272/273 physical/native package inventories found no missing file.
The persisted ABM power-on failure follows real modem QRTR removal.

Audit original NothingOSS SM8475 _ipa_init_sram_v3 and replenish RX paths:

- Install the two original0xdeadbeef guard words before all eight filter/
  routing regions, modem header/context, modem memory and PDN metadata.
  Use IPA5.1 inherited SW_AREA_RAM_DIRECT_ACCESS at register+0x10000,
  restricted-byte offset and actual geometry. Read back every owned write
  before commands or INIT_DRIVER. Preserve uC/descriptor region0..0x1280.
- Do not zero offset0x1000: it is uC shared memory in the actual IPA5.1
  layout, and native empty-image construction only references its existing
  local location.273's added DMA write there was not an original native
  initialization step. Remove it; keep actual original local-pointer format.
- Both native LAN and WAN replenish paths set IEOT and IEOB; use0x700 with
  BEI for polling. Previously only EOT was requested. Full blocks also need
  actual completion before their owners can recycle them. Keep both accepted
  physical EOT/EOB event codes, extent checks, rings and real QMI readiness.

Keep failure evidence bounded and AP-only. AP IRQ status also includes the
bad-SNOC bit; record its defined EE0 FEC/address/attributes and the owned
SMMU bank's fault registers on a real failure. Never read Q6 EE1, mask or
clear the cause, invent a completion, or publish a false mobile link.

Kernel/build/PAC/update/device outcomes recorded separately after execution.
No backup, image hash/readback comparison, synthetic packet success or
automatic reboot timer. Current Data, native runtime and media preserved.

Final274 native kernel compiled returncode0. The production IPA5.1
filtering bitmap was also checked against all non-test original mappings:
eight pipes/0x94e6 matches the existing implementation, so it is retained.
Actual INIT_DRIVER platform3 and control destination23 match the original
MSM_ANDROID and APPS_WAN_CONS definitions; no speculative value changes.
Fresh matching PAC closure and boot are in progress; device outcome pending.

274 deployment: complete final PAC closure missing_unique0, final boot
image built;319488 current OS bytes written after215MiB on-demand reads,
no system backup. The native runtime installed in272 is retained. Native
WDA rawIP2/QMAP enum5 and production8-pipe bitmap0x94e6 were checked and
kept; QMAP enum5 is the legacy format, not a false QMAPv5 feature claim.
Postboot observation currently pending.

Actual274:365931USBbytes, nativeiPhone stays enumerated. Still a real
ipa_hal.c2934/IRQ0x1800 fatal, no mobiledata. New bounded AP fault evidence:
SNOC_FEC0x9000000d, ownedSMMUbank71 FSR0x402/FAR0x146a9080. Table setup
clears FSR before enabling, so this is a current-generation translation
fault. Actual Pong DT ipa_smmu_ap explicitly declares identity MMIO
additional-mapping0x146a8000/0x2000, containing the exact fault address.
That required mapping and actualSMEM497IPAfiltertable mapping were absent
from the old AP-only DMA context.275adds those bounded native resources.
Do not claim SRAM/RX fixes by themselves resolved the fatal.
