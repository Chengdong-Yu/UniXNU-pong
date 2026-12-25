# Real TX codec clock ownership and IMS DCM control endpoint

The active full goal remains IMS registration, persistent native Dynamic
Island, real microphone and receiver integration. The user first removed
the SIM and has now reinserted it; qualify actual UIM readiness again before
any carrier-registration claim. No subscriber identity or credentials are
generated or logged. No system backup, Data reset, PR/push or reboot timer.

## Actual294 findings

The exact294 kernel compiled and PAC closure completed27/0. Native update
committed671744 OS bytes with219MiB of on-demand reads. The actual native
aperture windows accepted two persistent noninteractive backings, and the
original aperture controller/scene retained its real geometry. Speaker
playback still starts, receives WRITE_DONE and handles real PCM. Actual
card state changed while the SIM was removed; no network success is claimed
from the old installed card's prior result.

The preserved early log shows codec initialization stopped at stage4:
PRM refused the separate VA clock with status1. Dependent LPASS/SoundWire
MMIO was correctly skipped. Inspect the actual Pong va_macro DTS default
clock0 and original Nothing lpass_cdc_va_macro_swr_clk: TX_MCLK selects
TX_CORE_CLK to supply the master and fs-gen. The independent VA clock was
the wrong mandatory prerequisite for this board's selected branch.295
requests the actual shared TX core, bounded19.2/9.6MHz native attribute
choices, and still requires a real ACK before either macro or bus access.
This is not treating the refused VA vote as a success. Publish the actual
codec stage/error/identity on PongAudio so native diagnostics can read it
without rebooting merely to recover early logs. Capture remains unpublished
until a direct PCM route is implemented and qualified.

## Missing AP IMS DCM control interface

Add the actual local QRTR service0x302/version1/instance1 at owned port0x152,
using bounded request/reply queues on the existing modem transport owner.
The reference openimsd protocol distinguishes local DCM client registration
from carrier SIP/IMS registration. Handle local0x2e/0x34 only as software
endpoint control. Validate real PDP activation0x20 layout/slot; no usable
SIM returns real UIM-uninitialized37, and missing native IMS PDP ownership
returns DeviceNotReady52. Never ACK IMS activation with the ordinary
Internet PDP or invent an IP address. Unsupported link operations remain
unsupported. This prepares the real modem-requested dependency; full IMS
bearer/socket ownership and successful SIP registration remain required.
Do not present software service publication as a functioning VoLTE call.

The actual factory handset path uses TFA9873 receiver profile (selector1)
and AMIC1/AMIC5, not the Sheng AMIC3 route. Exact receiver fields were
extracted from the phone's private CNT; OS receiver switching and native
microphone capture remain incomplete and are not advertised as ready.
Build/deployment and actual device results are appended after execution.
