# IPA5.1 AP command DMA ownership

244 established a real READY USIM and actual ICCID/IMSI/MSISDN reads;
native USB pairing and bounded console captures succeeded. Physical DMS
still reports OFFLINE3 and rejects an explicit ONLINE command with
DeviceNotReady52. QMAP format negotiation is not packet connectivity.

245 begins the missing **AP-owned** GSI3.0 path using this Pong's original
NothingOSS revision`c402fcdb3a1523d10b15ef1123bced45456f7592` tables:
command IPA endpoint14/GSI channel12, AP EE0, LAN consumer16. It does not
execute Coachz IPA4.2 register tables or program TZ-owned global GSI banks.

* Allocate and retain an independent1MiB DMA arena and native4KiB table
  pool. Map only those owned pages at Pong's DT AP IOVA0x20000000 under
  exact SID0x5c0, using the same native4K programming/readback/TLB primitive
  as other Pong devices, serialized by the shared Apps-SMMU lease.
* Require actual PAS15 firmware authentication, physical MPSS readiness
  and GSI EE0 ENABLED. Read the actual IPA5.x flavor/version and GSI3.0
  capability registers, refusing insufficient/invalid hardware resources.
* Refuse an already-owned command12 or event0. Allocate event/channel by
  real GSI commands with50ms state deadlines, then program actual3.0
  contexts, native IOVA ring addresses, command endpoint DMA-only mode
  and command channel START. Never interpret an elapsed timer as success.
* Keep real masks, readbacks and retained resources on uncertain results.
  No packet receive ring, WAN endpoint, PDP ifnet or network success is
  exposed before the remaining IPA configuration and DMA path exist.
* DMS status now includes the actual optional offline-reason and
  hardware-restriction fields, preserving absence as unknown. This helps
  distinguish firmware/PRI policy from a generic ONLINE refusal.

The next steps depend on actual command-resource results: immediate
commands with real completion, IPA5.1 SRAM/route/filter configuration,
INIT_DRIVER/INIT_COMPLETE and WAN/PDP packet flow. A ready command channel
alone is not an initialized IPA modem data path.

Keep244 real SIM application selection, USB retirement/reconnect,
custom native charging audio, working storage/display/keys/WiFi/audio,
128GB Data and SystemOS. No image hashes/benchmarks/readback, PR/push,
reboot timer or automatic return to REC. Host and device outcomes remain
separate and are appended after the actual trial.

References: [UniXNU cellular porting](https://unixnu.com/zh/porting/baseband),
QcomBaseband protocol architecture, and NothingOSS `gsi.c`, `gsi.h`,
`gsihal-reg.c`, `ipa-utils.c`, `ipa-v3.c` and Pong's actual DT.
