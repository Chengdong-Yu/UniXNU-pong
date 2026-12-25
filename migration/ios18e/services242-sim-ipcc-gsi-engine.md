# Ready SIM application, native RFS policy and GSI3.0 firmware engine

Target remains Pong SM8475/X65/IPA5.1/GSI3.0, native22G100 arm64e.

## Inputs from241

UFS root boot and native USB pairing recovered; SpringBoard window metadata
was present.44QRTR services remained alive. Native SIM tray reports a card,
but early card state included no-ATR3 and later returned present. DMS mode3
is OFFLINE; NAS0 and CS/PS2 mean not registered/attached. DMS MSISDN returns
UimUninitialized37 and an explicit physical ONLINE request returned52.
The DPM/WDA operation responses are successful, but uplink/downlink format
is0/0 despite the QMAPv4 request. That was not accepted as QMAP success.
ABM's real Data log still resets for filesystem-sync transport every30s.

## Changes

* Native22G100 FSModule initializes its own enabled flag unconditionally,
  independent of the radio capability function. Under the existing secure
  Pong firmware-owner policy, its exact UUID/instruction-qualified
  constructor now selects its existing disabled configuration before
  event subscriptions. No dummy refs endpoint or file-sync reply exists.
  The actual Qualcomm QMI RMTFS owner/NV shadow is retained.
* Real UIM CardStatus selects an actually READY SIM/USIM on physical slot1.
  The public ReadTransparent ABI reads card EF_ICCID and that actual
  application's EF_IMSI with its bounded real AID. The read-only result is
  endpoint/transaction/result matched, decoded with upstream helpers and
  provided to BSP activation only while this physical card is present.
  Card/application change revokes old identities. PIN/PUK, logical-slot
  switching, SIM writes and synthetic subscriber results are absent.
* Pong DT wiring is preserved:0x0ed18000, GIC261, modem IPCC client2 signal0
  GLINK and signal2 SMP2P. They share the existing AOP/ADSP receiver and
  wake only the modem owner. Per-owner actual IRQ counts are exposed in
  the bounded status snapshot. Its safety poll is1ms, as in the upstream
  transport integration; real IRQs still wake it immediately. This avoids
  adding20ms on credit/intent work without a new edge.
* DPM is still the real IPA5.1 endpoint2/23. WDA now GETs actual format
  after SET, with bounded QMAPv4→QMAP→unaggregated raw-IP negotiation.
  The recorded format is what the modem returned; it is not interpreted
  as a completed QMAP/PDP datapath.
* The existing PAS15 load omitted NothingOSS's actual pre-firmware GSI
  configuration and post-load engine enable. `PongModemGsi3.h` provides
  the exact3.0 inherited register offsets, peripheral base, back-pressure
  matrix,19IEP pointers, separate MCS enable and config0x205. It runs only
  with actual IP0 ACK, no foreign enabled engine, and this board's PAS15
  load. Real readback and a100ms status deadline gate engine readiness.
  All MMIO stores retain the register31 workaround proven necessary in
  the UFS path. Uncertain resources remain owned.

## Remaining integration

GSI engine readiness is separate from DMA channel/event-ring ownership,
IPA5.1 local memory/route/filter initialization, INIT_DRIVER/INIT_COMPLETE,
WDS session and QMAP/PDP traffic. These remain incomplete until separately
implemented and observed. No ifnet or packet success is fabricated.
MSISDN may be absent even on a usable SIM; no telephone number is invented.

Current-source UFS fix retained. Data128, SystemOS, USB pairing, WiFi,
audio, display/keys/Glyph and preferences retained. Changed OS bands only;
no image hashes, benchmarks/readback, PR/push or automatic reboot.

Sources: [UniXNU baseband integration](https://unixnu.com/zh/porting/baseband),
HoshinoYumeka/chiba233's QcomBaseband, libqmi UIM definitions, and actual
NothingOSS SM8475 revision`c402fcdb3a1523d10b15ef1123bced45456f7592`
`gsi.c`, `gsihal-reg.c`, `gsihal-reg-i.h` and Pong DT.

Host build and device results are recorded separately after compilation
and the actual temporary boot.

## Actual242 failure and243 correction

242 temporarily booted but stopped before launchd/USB, after IP0 clock ACK.
REC console confirms OS, SystemOS and128GB Data all mounted. The newly
inserted global GSI preparation did not return. This was an integration
error: the original NothingOSS `ipa-v3.c`9435–9443 explicitly restricts
`ipa3_gsi_pre_fw_load_init` to IPA3.0/emulation; IPA3.1+ hardware delegates
global configuration to TZ. Its signed MDT/PAS15 path does not run the
manual loader's `gsi_enable_fw` either.243 removes the inapplicable global
MMIO implementation while retaining the signed PAS15 flow and real,
read-only EE status. It preserves the SIM reader, IPCC and WDA fixes.
No242 SIM/data/engine success is claimed.
