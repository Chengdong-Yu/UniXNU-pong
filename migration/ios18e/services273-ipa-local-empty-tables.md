# IPA5.1 local empty filter and routing tables

Original NothingOSS SM8475 ipahal_fltrt.c uses local SRAM offset0x1000
for all empty routing and filtering tables on IPA5.1; only IPA4.0 uses
DDR empty tables. Pong incorrectly initialized every common table entry
with the AP SID5c0 IOVA0x20040000. A valid AP mapping does not establish
that Q6 packet producers can fetch that same virtual address.

Use the exact native local format from create_tbl_addr(false):
(byte_offset/8)*128+1, local-bit1, encoded0x10001. Zero the actual common
8-byte terminator with a real owned DMA_SHARED_MEM command before table
header initialization. The entire context/terminator batch must produce
its actual GSI completion before INIT tables and physical QMI handshake.
Keep owned header upload buffers, real physical fences, SRAM boundaries,
modem route-index partition and filter bitmap. Do not report modem filter
rules hardware-installed merely because their request was cached.

Keep the272 consumer UL0/DL1 selection, native GSI fetch policy and resource
special index corrections. Remove the unqualified Q6 EE1 status read from
the failure path; print real SMEM fatal reason first and inspect only actual
AP-owned registers. No physical IRQ mask/ack, forced reset recovery, fake
network/IP or modem result. Current Data and native runtime preserved,
ordinary/panic/host reboot timers remain disabled.

Compile native arm64e, derive fresh PAC map/closure, generate current boot
namespace, write only actual changed OS blocks and boot temporarily. No
system backup, firmware hash, readback comparison or benchmark. Actual
registration, WDS addresses, mobile TX/RX and settings page still unqualified.

REC original persist RFS inventory contains exactly two regular files,
server_check.txt/server_info.txt; both are the already-staged real seeds.
No additional persist RFS file was found to copy.272 pstore confirms the
prelaunchd native Mav24 union view actually mounted successfully (result0).
The later Data path report was stale; do not attribute it to272 helper
execution.273 kernel compiled returncode0; fresh map/boot in progress.

The context batch now contains five commands. Its former software cap4
would silently reject that batch; raise the bounded cap to8, below the
real command endpoint20-TLV budget and owned256-TRE/payload capacity.
Recompile before deriving final PAC bindings; the obsolete first mapping
process was stopped deliberately because it read the pre-correction kernel.

Final273 compile returned0 after the five-command cap correction, source
mtime precedes the result. Fresh PAC closure mapping_complete=true and
missing_unique=0. Only331776 current OS bytes written after256MiB on-demand
filesystem reads, no backup. Fastboot Sending2.693s/Booting10.176s OKAY.
Native iPhone USB enumerated and the single45second functional observation
is running; network outcome remains pending until actual replies examined.

Actual273:521666liveUSBbytes, native iPhone enumeration and paired native
MobileDevice connect/validate/session/diagnostics all0. The Q6 MMIO
regression is removed: no captured XNU panic or900e transition. Physical
MPSS still fails with ipa_hal.c:2934/IRQ_STTS0x1800. AP status0x181008d,
LAN_TX0/WAN_TX1 confirmed, no LAN DMA completions; stage10 actual3 command
completions. Thus neither native TX selection nor local table pointers
prove the modem/packet failure fixed. All PDP families remain absent and
TX/RX0. The explicit zero at0x1000 was not part of the original flow and
aliases its uC shared area: remove it in274. Keep the original local pointer
format, preserve uC-owned content and install native SRAM canaries.
