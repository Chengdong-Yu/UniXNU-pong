# Integrated IPA5.1/WAN/PDP chain and real Files music presentation

Target: actual Pong SM8475/X65, iPhone17,2 iOS18.6.2/22G100 arm64e.
The user requested an integrated repair before another device trial.

## Full chain implemented in this candidate

Replace the artificial first pipeline-clear ordering command with the
original IPA cold-start order: HDR_INIT_LOCAL, context/modem/stat memory,
then IPv4/IPv6 filter and route initialization. Use actual IPA5.1 SRAM
partitions and native payload layouts. Every command batch still needs
matching real GSI event completion before dependent work. Empty rule
tables contain pointers to a retained, DMA-owned actual terminator; they
do not claim any carrier rules or IP connection. Memory ownership is
transferred to modem initialization only after actual hardware setup.

Add the physical IPA host QMI service49/v1/instance1, real discovery of
the modem's49/v1/instance2 and a transaction/endpoint-matched INIT_DRIVER
exchange. Requests use Pong's real SRAM offsets, route counts, stats and
control-consumer23, not Coachz4.2 constants. Answer actual registration/
uC-complete requests, then send INIT_COMPLETE only after the physical
driver and uC completion conditions hold. Unsupported messages retain
errors. A request accepted into the transport is never itself readiness.

Add actual dedicated GSI11/AP ep2 TX and GSI1/AP ep23 RX resources under
the existing exclusive SID5c0 native4K arena. Each ring/event/pointer and
payload slot has disjoint bounds. Preserve foreign-resource checks and
hardware state deadlines. QMAP without checksum offload matches the
modem's actually negotiated rawIP2/QMAP5; negotiate that format first and
require it for readiness. Send the intact software-checksummed MAP frame
via actual AP producer2 in native DMA mode to Pong's Q6 WAN consumer21,
without pretending to install host offload/filter rules. TX retains owned packet slots
until a matching FIFO completion; RX validates actual completion length,
channel, TRE ownership and QMAP lengths before delivering real packets
to the appropriate mux/PDP interface. Bad/uncertain DMA retains resources
and revokes readiness. No packet counter, IP address or link result is
invented. On modem reset/linkdown, real readiness becomes false.

The already registered raw-IP pdp_ip0..3 interfaces now have an installed
physical send/ready/receive backend. Matched WDS family state AND actual
IPA/QMI/WDA readiness gate IFF_RUNNING and packet flow. Keep IPv4/IPv6
lifecycles independent. Generic media queries report the actual link
state and initialized medium instead of repeated unsupported errors.
If native iOS requested ONLINE while IPA was absent, retry once only
after the physical handshake, provided no later non-ONLINE/airplane intent
replaced it. Do not force an unsolicited permanent radio policy.

## Music in Files

The original MP3 already resides in Data after native paired USB AFC
success4471296bytes. Actual MCM metadata identifies the phone's real
`group.com.apple.FileProvider.LocalStorage` container, containing a real
`File Provider Storage` root. A scoped mobile helper receives that actual
container UUID as a private per-phone input, rechecks its identifier and
directory ownership, and copies the existing Data MP3 to its Music child.
No guessed UUID, fake provider, symlink to another sandbox or new app is
used. The file therefore lives in the provider enumerated by Files under
On My iPhone/Music. Commit a one-time marker only after actual fsync and
rename; preserve later user choices. Private metadata and audio never Git.

## Qualification

Follow the layers and checkpoints in the
[UniXNU baseband guide](https://unixnu.com/zh/porting/baseband).
Source build, physical DMA completion, IPA handshake, modem ONLINE,
NAS registration/PS attachment, WDS session, actual TX/RX and native Files
presentation must each be observed separately. This code does not prove
the device has attached or transferred mobile IP packets before its trial.
Preserve all current UI/USB/AFC/WiFi/audio/brightness/input/Glyph functions,
128GB Data, SystemOS, default ringtone, charging sound and lock policy.
Only changed OS bands, no automatic reboot, PR/push or image audit.

Final host result: full current-source kernel compiled returncode0; object
mtimes include every final WAN, format, radio-intent and PDP change. Files
helper compiled from its final source.27-component native closure reports
zero unresolved targets.40MiB changed OS bands committed; Data128/SystemOS
untouched. The matching actual251 boot-final is selected for the device trial.

Actual251 outcome: Fastboot Sending2.710s/Booting10.176s OKAY, native USB
and pairing returned. The real Files helper exits0 and its log confirms
4471296bytes copied into the actual LocalStorage Music child; unmounted
Data directory metadata confirms the file there. The user subsequently
requested the root directly, addressed by252. Cellular is still blocked:
first HDR command consumed but no completion, so dependent WAN/QMI stages
remain honestly unstarted.252 audits native hardware configuration and
command-control acknowledgement without discarding the integrated chain.
