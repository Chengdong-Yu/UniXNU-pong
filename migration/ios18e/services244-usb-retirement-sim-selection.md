# Cable-off USB retirement and real USIM application selection

## Actual243 device evidence

243 reached native userland, loaded signed PAS15, and read actual GSI EE0
status1. This confirms the signed TZ-owned path progresses; the242 global
MMIO preparation was inapplicable. Physical MPSS retained43–44 services.
WDA actually negotiated raw-IP2/QMAP5 in both directions. These facts do
not establish IPA DMA channels or PDP traffic.

USB power, PHY, independent SID0 DMA and host CDC/Mux configuration all
succeeded. A real PMIC cable-off transition then preceded the generic
`controller failed, output stopped` line. The only silent failure branch
there was waiting for DEVCTRLHLT after clearing RunStop, with active
transfers and undrained events. Subsequent real PMIC replug transitions
could not revive the terminated USB worker.

Native RFS policy logs confirm the exact22G100 FSModule-disabled selection
ran. ABM advanced beyond filesystem-sync resets, but now restarts on NAS
ATCS timeouts. Physical slot1 later reports a real USIM at application
state1/DETECTED, not READY; DMS MSISDN returns UimUninitialized37. No
subscriber identity or network registration is fabricated.

##244 repair

* Track the actual STARTTRANSFER resource index for each owned endpoint.
  Real completion clears ownership. Before cable-off RunStop0, issue
  ENDTRANSFER/ForceRM with those actual indices, including the control
  endpoint. A failed endpoint command still retains DMA and reports error.
* While waiting for hardware halt, consume/acknowledge actual event bytes
  without rearming DMA. Do not permanently terminate USB merely because a
  cable-off halt did not complete during a plain250ms wait. Existing DMA
  is never reused before actual DEVCTRLHLT. Real PMIC disconnects are
  debounced150ms; no permanent fake VBUS/session bit is introduced.
* After confirmed halt, disconnect the Mux session and preserve the lease.
  On the next real cable-on event, perform DWC_usb31's required core soft
  reset, re-establish event descriptors/EP0 and then RunStop. Native
  descriptors, pairing, CDC commands and bounded error checks remain.
* A physically present detected USIM with a real bounded AID and primary
  GW index0xffff may be selected through actual UIM ChangeProvisioning
  Session0x38. This is runtime application selection, not NV writes,
  logical-slot switching, PIN/PUK bypass or a synthetic READY indication.
  At most3attempts per observed card/application identity are allowed.
  An already selected slot/application is never stolen. The successful
  response is not treated as READY; the next real CardStatus must say so.
* ICCID may be read at physical card/MF level before application READY.
  IMSI waits for real READY. Pending real application state is refreshed
  every2s rather than leaving the UI stale for30s. Actual card change
  revokes both cached identities before native carrier matching resumes.

243's user-supplied native charging sound, UFS fix, RFS policy, IPCC
shared-owner/1ms safety poll, WDA negotiation and actual PAS15 path remain.
128GB Data/SystemOS and all other working board resources remain intact.
No automatic reboot, PR/push, benchmark, image hashes or readback.

GSI channels, IPA initialization and PDP packet flow still require real
implementation/qualification; QMAP negotiation alone is not mobile data.

References: [Linux DWC3 soft disconnect/connect](https://github.com/torvalds/linux/blob/master/drivers/usb/dwc3/gadget.c),
libqmi UIM0x38/CardStatus definitions, and
[UniXNU cellular porting](https://unixnu.com/zh/porting/baseband).

## Actual244 outcome

The native source kernel compiled;27-component closure has zero unresolved
targets.64MiB changed OS bands were committed, keeping SystemOS/Data128.
Fastboot Sending2.736s/Booting2.374s returned OKAY. Three45second native
USB captures completed, followed by a separate bounded physical ONLINE
request capture. The CDC interface remains available. Mac native
Connect/ValidatePairing/StartSession and diagnostics request/reply all
returned0. This qualifies the current connected USB session; the new
unplug/replug retirement path still needs an observed physical cable cycle.

The real USIM PrimaryGW selection returned0. CardStatus then advanced
DETECTED1→personalization-check4→READY7. Actual read-only EF_ICCID and
EF_IMSI both succeeded, and physical DMS GetMSISDN subsequently succeeded.
Snapshot presence flags confirm ICCID/IMSI/MSISDN without printing values.
Actual IPCC callback counts increased from930/2 to2128/2 for modem
GLINK/SMP2P, demonstrating the shared interrupt path is active. PAS15 is
authenticated and real GSI EE0 status is1. Actual DPM/WDA raw-IP2/QMAP5
negotiation is accepted; transport TX queue reached0 in the third snapshot.

Mobile data is **not** qualified: DMS remains OFFLINE3, NAS status has
InformationUnavailable74, and one explicit ONLINE command after real SIM
READY returns DeviceNotReady52. Native CoreTelephony still reports
SIMStatusNotReady despite the physical card/app being ready. The missing
physical IPA/GSI initialization/rings and PDP path remain separate work;
no native SIM or network result was replaced with a fabricated success.
The phone is left running with automatic reboot disabled, as requested.
The user-provided native charging resource remains installed; audible
charging playback is not claimed without a real connect/play observation.
