# Original IPA hardware policy, GSI control acknowledgements and Files root

251's integrated physical WAN implementation compiled and booted without
captured CommCenter crashes, but the first hardware command still times
out, so dependent rings/QMI remain correctly gated off. The Data Files
helper actually succeeded: its native LocalStorage Music entry contains
4471296bytes and its log reports a completed copy. The user then asked
for the original MP3 directly in the On My iPhone root.

## Retained integrated data path

Keep251's complete native cold memory/table initialization, actual IPA
host QMI exchange, bounded GSI11/1 WAN rings, raw QMAP5 sender/receiver,
PDP WDS/family routing and native radio intent. Do not roll them back or
manufacture readiness. This revision repairs prerequisites shared by that
entire chain and records exact physical endpoint configuration on failure.

## Original hardware policy

Audit the actual NothingOSS `ipa3_init_hw`, `ipa_comp_cfg`, `ipa3_cfg_qsb`
and `ipa_cfg_qtime`. Before MPSS starts, set actual IPA5.1 COMP_CFG's
multi-inorder read/write-disable bits7/8, the original5.1 QSB field
encodings (zero-initialized records, not4.2's12/8), timestamp shift fields,
100us/1ms/10ms/10ms granularity and the real XO divider enable sequence.
Preserve reserved fields and the native divider value; require readbacks.
Do not touch firmware-owned global GSI mappings, RX-HPS resource ownership
or use emulation firmware setup routines.

The GSI command helper previously polled the new state without completing
the original command-control interrupt handshake. Add mask/clear/restore
for only the owned resource and actual type. Acknowledge real pending
control bits across ALLOCATE/START, retain state deadlines and never
substitute an IRQ flag for the required DMA completion event. On failure
snapshot command endpoint CFG1/TLV/AOS and actual control/EOB status;
those values separate a secure endpoint mapping problem from packet work.

## Native SIM ABI confirmation

The actual22G100 libCommCenterMCommandDrivers UUID6f901757-71e4-3657-b783-
7185f64c2692 contains the real queryCsn_sync implementation. Its actual
asVinylDriverError maps516/0x204 to error6, consistent with upstream's
explicit no-legacy-CSN result. Preserve this scoped bridge error; do not
invent CSN/EID/SIM or replace an actual physical card state.

## Files root

Use the same runtime-validated actual LocalStorage container from251,
but copy the existing USB-uploaded Data MP3 directly into its real
`File Provider Storage` root. Commit a distinct one-time marker after
actual fsync/rename. Preserve the Data media source, native AFC access,
default ringtone, charging sound and future user choices. This is a file
in the provider's actual root, not an alias, guessed domain or UI flag.

Changed OS bands only; preserve Data128/SystemOS and all working Pong
functions. No automatic reboot timer, PR/push, benchmark or image audit.
Qualification requires actual command/SRAM/QMI progress, NAS/PS attach,
WDS addressed sessions and real TX/RX; code presence alone is not mobile
data connectivity.
