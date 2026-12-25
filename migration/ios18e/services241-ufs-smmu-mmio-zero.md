# UFS root timeout during SMMU handoff

## Actual240 device failure

The240 console reaches UFS host quiescence and an exact SID0xe0 mapping:
firmware bank2, selected bank74, hardware75banks/113groups. It does not
return from context programming. BSD later reports
`Failed to mount root device @IOKitBSDInit.cpp:996`. There is no launchd,
CommCenter or cellular runtime qualification in this boot. Independent
pmsg records show the A730 reached its authenticated CP fence and actual
Metal publication; that is not proof that root storage or the UI started.

## Source/object evidence and repair

The240 `configureUfsSmmu` object contains `str wzr, [x9, x10]` at its first
SCTLR-zero write. The Linux ARM-SMMU source documents Qualcomm firmware
register-emulation bugs for stores sourced from architectural register31
(WZR/XZR). This matches the last observed UFS phase, but the exact causal
link still requires the new device result.

241 forces MMIO values through an early-clobber writable general register
with an explicit MOV/STR sequence. Zero remains zero; no register setting
is substituted. Existing DSB ordering and all real readbacks remain.
The SMMU configurator also avoids a redundant SCTLR write when the actual
read already reports all-zero disabled state. Nonzero disabled controls
are still cleared and checked. A single progress line follows successful
context readback.

No bank range, DMA width, firmware SID, resource ownership, global SMMU
state, storage window or disk contents are relaxed. No global SMMU reset,
unrestricted bypass, fake root media or ignored panic is introduced.
The240 native filesystem policy, real MSISDN reading, status refresh and
DPM/WDA preparation are retained. Ordinary/panic/host automatic reboot
remain disabled as requested.

Build,27-component closure, matched OS namespace and actual device results
are recorded separately. The OS source is refreshed in REC; installation
writes changed OS bands only, preserving SystemOS and128GB Data.

Reference: [Linux ARM-SMMU Qualcomm register31 warning](https://github.com/torvalds/linux/blob/master/drivers/iommu/arm/arm-smmu/arm-smmu.c).

## Actual241 result

Fastboot Sending3.462s/Booting5.534s returned OKAY. Root boot progressed to
native SpringBoard window snapshots; USB re-enumerated as iPhone and actual
Mac Connect/ValidatePairing/StartSession all returned0. The real IMEI has
15digits and native tray status reports InsertedWithSIM. This is evidence
that the240 root-mount regression was cleared by the current-source fix.

Cellular remained incomplete:44QRTR services, DMS mode3/OFFLINE,
NAS registration0, CS/PS detached2. Card states temporarily varied before
slot1 returned present. DMS MSISDN reports UimUninitialized37; one explicit
physical ONLINE command returned DeviceNotReady52. DPM/WDA command result
codes are0 but reported raw-IP aggregation is disabled0/0, so the requested
QMAPv4 format was correctly not qualified. ABM Data logs still show its
independent Apple FSModule resetting every30seconds despite the capability
override.242 handles the actual FSModule configuration and read-only ready
SIM application identity, not a fabricated carrier or packet result.

The host explicitly entered REC for the next source/update iteration after
three45second USB captures and a separate bounded command capture. There
was no reboot timer or automatic post-boot reboot.
