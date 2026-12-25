# Native ABM filesystem policy, subscriber read and data-port control

Target: Pong/SM8475, X65, IPA5.1/GSI3.0, iOS18.6.2 22G100 arm64e.

## Device evidence before this change

239 kept the real MPSS transport online with44 services and a physically
present SIM; the user confirmed SIM identification. Native ABM's Data log
nevertheless recorded `failed establishing transport for filesystem sync`
every30seconds. Its software initialization repeatedly restarted while
PAS/SMP2P/QRTR remained alive. The initial DMS operating-mode and failed NAS
queries were never refreshed, so their cached values did not prove current
radio state. No packet connectivity was demonstrated.

## Changes

* `baseband_rfs18.h` reports the unsupported **Apple** remote-filesystem
  capability as false in CommCenter only, under the existing root-owned
  Pong firmware-owner policy. Both native capability entry points match
  the original22G100 UUID and instructions before modification. It does
  not publish a dummy `refs` endpoint or acknowledge a filesystem transfer.
  The actual Qualcomm QMI RMTFS service, factory NV snapshots and bounded
  per-boot write shadow remain unchanged.
* Matched DMS GetMSISDN0x24 reads the modem's real number. Valid bounded
  digit strings (optional leading `+`) are published as `PongModemMSISDN`;
  empty successful replies remove the property. The MobileGestalt adapter
  uses it for PhoneNumber/MSISDN only when present. No subscriber number
  is generated and no identifiers are printed in logs.
* Read-only DMS mode, NAS and UIM status retry periodically, including after
  the former three-attempt exhaustion. Explicit SetOperatingMode is still
  bounded and never becomes an automatic repeated radio-on policy.
* BSP provisioning TLVs0x4f/0x50 now follow the upstream software bridge's
  provision gate when actual firmware is ready. This describes absence of
  Apple's firmware activation gate, not network authentication or a data
  subscription. Actual ICCID/IMSI remain conditional on matched physical
  SIM reads and are revoked on disconnect/removal.
* Native WDS/QOS endpoint information is translated from PCIe to
  embedded4/1 using the upstream protocol helper. A native bind requests
  actual DPM OpenPort/WDA raw-IP/QMAPv4 configuration first. DPM names
  Pong IPA5.1 WAN producer2/consumer23, taken from NothingOSS's table;
  Coachz IPA4.2 endpoints1/9 are not used. Native bind traffic waits for
  the actual QMI response; missing service, timeout or refused format is
  returned as a real prerequisite failure.

## Scope and remaining work

The IPA5.1/GSI3.0 DMA rings, endpoint configuration, INIT_DRIVER /
INIT_COMPLETE, QMAP receive/transmit and native PDP packet path remain
incomplete. DPM/WDA acknowledgement alone must not be presented as a
working mobile-data session. No empty PDP network interface is published.

The source kernel compiled and the27-component native closure had zero
unresolved targets. Matching OS updates use7changed bands/56MiB, keeping
SystemOS and128GB Data. No image hashing, benchmarks, readback comparison,
PR or push. `pong_panic_rec=0` and `pong_capture_seconds=0`; the final trial
is left running with no automatic host or guest reboot.

Device outcomes are recorded separately after the actual temporary boot.

### Actual240 outcome

The user reported a log/menu stop. REC pstore establishes a kernel root
mount panic, not a cellular userspace failure: UFS stops immediately after
the exact SID0xe0 bank2→74 handoff announcement and BSD later panics at
IOKitBSDInit.cpp996. USB and launchd were not reached. Thus the new ABM
policy, MSISDN and DPM/WDA runtime results are still unqualified.241 repairs
the underlying UFS MMIO path without reverting these cellular changes;
see `services241-ufs-smmu-mmio-zero.md`.

References: [UniXNU baseband porting](https://unixnu.com/zh/porting/baseband),
HoshinoYumeka/chiba233's `QcomBaseband/baseband/coachz_bb_data.h`,
NothingOSS SM8475 revision`c402fcdb3a1523d10b15ef1123bced45456f7592`
`ipa-utils.c` IPA5.1 endpoint table, libqmi DMS/MSISDN wire definitions.
