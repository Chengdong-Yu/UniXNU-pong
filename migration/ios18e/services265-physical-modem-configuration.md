# Physical modem configuration and refusal metadata

Keep the NAS multiplexer validated on device263. Device264 proved the
transient radio cycle fails physically: ONLINE returns52 and LOW_POWER
returns60. It did not fix registration.

Read physical PDC service36 GetSelectedConfig22 for platform type0 and
software type1. Match the physical endpoint/transaction acknowledgement
and indication token. Report active/pending configuration presence only
from a successful, bounded indication. Do not load, select, activate,
delete or log configuration identifiers or contents. This separates
Apple IPCC handling from the modem's selected Qualcomm configuration.

Record the physical DMS failure TLV10/u32 as numeric metadata whose meaning
was initially unknown (qualified below after the physical trial). Accept actual GetOperatingMode OfflineReason values
of2 or4bytes and HardwareRestricted values of1 or4bytes. Missing fields
remain unknown.

Compile the current arm64e kernel and derive fresh bindings. Stage the
matching firmware namespace through native APFS writes over on-demand
REC reads, then boot temporarily. No full-system backup or reboot timer.
Actual radio ONLINE, NAS registration/PS attachment, WDS and WAN traffic
remain separately required for mobile-data qualification.

## Actual265 device result

Kernel returncode0; native closure27/0; changedOS323584bytes after246MiB
on-demand reads, no backup. Fastboot Sending2.694s/Booting10.175s OKAY;
four45second captures completed. Native USB pairing/session/diagnostics
returned0 and IMEI remains15digits. SIM tray contains a card.
NAS16logical/2physical,48accepted48physicalresponses0pending0orphaned,
3physicalindications. Both PDC platform0/software1 returned successful
token-matched indications: active1,pending0. PDC configuration absence
does not explain this trial. DMS ONLINE returns52 with TLV10/u32=1;
LOW_POWER returns60. Native Qualcomm2024 DMS schema identifies failure1
asRFsoftwareinitializationfailure (RF_SW), not a SIM or carrier rejection.
Radio remainsOFFLINE3,NASnotregistered0,CS/PSunknown2,WANtx/rx0.
No mobile-data success claimed. Phone left running with CDC after capture.

Schema reference (metadata only, no third-party source copied into this
repository): https://github.com/aospa-op13/proprietary/blob/tmp/qcril-qmi-services-headers/device_management_service_v01.h
QCOM DMS SetOperatingMode response defines the optional fail_reason enum.
The actual modem's matching failure field is evidence of RF software init
failure; it does not identify the particular missing RF dependency yet.

## Follow-up scope

Do not repeat ineffective aggregate-credit or LOW_POWER workarounds.
Preserve the NAS client-capacity fix. Qualify DMS GetDeviceStateInfo7c
(native modern header: init state and RF failure reason), and inspect
actual RF initialization dependencies. The QRTR receiver currently drops
unmatched host-service lookup diagnostics, while the existing GLINK owner
has bounded unknown_names not included in modem snapshots; capture those
metadata before choosing additional host services.

Public linux-msm/diag router supports DIAG over QRTR service4097: raw
instance0=modemcontrol,1=command,2=data (not normal instance<<8 packing).
Its physical command framing and feature negotiation need implementation
before any read-only RF/NV diagnostic operation. Do not fabricate an RF
initialization result, alter calibration/NV, or reuse another board's RF
card parameters. Locally cached public references live under PongDev;
third-party modem source/restore inputs are not part of the public port.
