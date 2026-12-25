# Restore actual Pong IPA SMMU dependencies

274 hardware evidence: physicalMPSS ipa_hal.c2934/IRQ0x1800 failure and
ownedAPSID5c0bank71 SMMU_FSR0x402/FAR0x146a9080. The context programmer
clears FSR before enable, so this belongs to the current mapping generation.

Actual original Pong DT ipa_smmu_ap requires:
- additional-mapping: IOVA0x146a8000 ->PA0x146a8000,8192bytes, MMIO.
- SMEM_IPA_FILTER_TABLE497, size0x9000 in the actual AP/modem partition.

NothingOSS SM8475 ipa3_ap_smmu_probe maps the exact first range with
IOMMU_READ|WRITE|MMIO, allocates/looks up item497, then maps its actual
physical extent with normal noncached read/write attributes. This is
independent of the ordinary0x20000000APDMAarena. Previously Pong mapped
only that arena, so real firmware access0x146a9080 translated nowhere.

Allocate497 under the existing realSMEMhardware/local locks beforeMPSS.
Require actual itembounds and at least the DT-required size; derive physical
address from the actual partition, round only its native pages. Build
three sorted disjoint native4K ranges: boardMMIOtwo pages, actual owned
1MiBDMAarena, actualSMEM497pages. Existing8pagetablepool/explicitleafbudget
remain bounded; refuse invalid geometry/capacity or conflicting aliases.

Add bootstrap Device-nGnRE AttrIdx2/MAIRbyte0x04 to the generic4Kbuilder
and context encoding. ExistingnormalNC/WB profiles retain exactMAIR0xff44.
Devicepages cannot execute. Existing live/audit APIs explicitly retain
their0/1cacheprofiles, so no unsupported liveDevicefeature is advertised.
No identity mapping of allDRAM, globalbypass, adjacentTZlogpage or fabricated
resource/completion. Physicalpacket/networkready gates remain real.

Finalkernel/PAC/install/postboot results are recorded separately below.
No fullsystembackup, hash/readbackcomparison, benchmark, radio/SIM/IP
substitution or automatic reboot timer. Preserve current native runtime
and all accumulated USB/WiFi/audio/GPU/Data support.

Host275: final native kernel compilation returncode0 after all Device-MAIR
and actualSMEM allocation/mapping changes. Existing normal-only context
MAIR remains0xff44; Device bootstrap uses0x04ff44. Fresh native PAC and
matching boot stages are separate and in progress; no networking claim.

Deployment275: final PAC closure0missing, matched boot generated. Only
352256actualOSbytes updated after216MiB on-demand reads; Data/SystemOS
preserved and no system backup. Linux original io-pgtable-arm.c confirms
IOMMU_MMIO Device MAIRbyte0x04. Temporary boot/functional observation is
in progress, networking still unqualified until actual runtime results.

Actual275 functional result: nativeUSB stays enumerated, MobileDevice
connect/pairing/session/diagnostics all0. Captured actual49QRTRservices,
modem stage8/error0,ONLINE0,RFinitializationREADY2. NASregistration1 and
PSattachment1 observed in matched physical GetServingSystem replies;
NASbroker120accepted/120replies/0pending. RealIPA/uC/INIT handshake and
DPM/WDA ready1/error0. No MPSSfatal observed during the45second capture.
ActualIMEI/MSISDN/ICCID/IMSI presence reported, contents omitted. This
qualifies the original missing mapping fix and actual network registration
for this observation, not long-term stability or mobile IP. PDP interfaces
stillfamilies0/blocked1 andTXRX0: iOS data context remains to be established.
Do not mark the full mobile-data goal complete. Phone left running.
