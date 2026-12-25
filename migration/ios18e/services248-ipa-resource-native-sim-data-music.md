# Pre-MPSS IPA5.1 resource allocation and native legacy SIM initialization

247 retained native USB pairing and the real USIM reached READY with real
ICCID/IMSI. Mobile data remained unavailable: immediate-command completion
still timed out, despite the GSI3.0 QoS offset correction. Do not mark the
earlier QoS repair as a complete data-path fix. The LocalStorage container
import failed (exit3), and native host AFC timed out with0xc. No original
MP3 Data-copy success was claimed from staging alone.

## Actual missing startup dependencies

NothingOSS IPA_5_1 defines source/destination resource budgets before
channel work. Pong had authenticated PAS15 and started a GSI command
channel without configuring those IPA packet-context, descriptor-list,
descriptor-buffer, HPS-DMAR and acknowledgement pools. GSI STARTED does
not mean the downstream IPA can allocate resources to process a command.

Install the exact IPA5.1/MSM tables before PAS4 starts MPSS, after real
IP0/PAS15 prerequisites. Preserve reserved bits, check actual register
readbacks and keep TZ-owned global GSI configuration untouched. Refuse
dependent command DMA when resource setup fails. Retain the real event,
SMMU and fence checks; no elapsed timeout becomes completion.

The subsequent audit of the same original `ipa_dp.c` also confirms
`db_in_bytes=1`, direct-mode doorbell, command low_weight15 and escape
prefetch with threshold24. Program bit24 and weight15 in the actual GSI3.0
QoS word. This must match the real byte-address-valued ring doorbell;
leaving its units at the default is not compatible with those pointers.
The final248 image is rebuilt after this correction; the earlier unbooted
248 boot-profile is superseded by boot-final.

The native bridge also omitted upstream's legacy Vinyl GetCsn handling.
For only service0xe5/message0x1000/command1, validate the six-byte command
and slot1..2, return the actual transport limitation NoCapableUICC0x204.
This is an explicit error, not a fabricated CSN, EID, card presence,
carrier activation or network registration. GenericNotSupported leaves
the native legacy query unfinished. Other unsupported operations keep
their errors; physical UIM continues to supply card and subscriber data.

AppleBaseband, the actual board/control clients and qmux1/2 already publish
over the real PAS4/GLINK/QRTR owner. Full PDP publication still requires
the actual IPA WAN DMA and packet hooks. Do not copy upstream's blanket
zero-success AppleIPAppender methods or publish a working packet interface
when the physical backend is not ready.

## Explicit direct Data music copy

The user clarified that the original MP3 should simply be copied to Data.
The native mobile helper now writes
`/private/var/mobile/Media/Music/宇宙的不可思议 - 梦限大MewType（官方MV音频）.mp3`
without MCM, LocalStorage or a fabricated file-provider domain. Validate
the real directory owner/path, input type/extent and exact requested name;
copy through a private temporary file, fsync and atomically rename. The
source remains a private build input, never Git content. Native charging,
default ringtone and disabled lock sound are preserved.

Use the user's current iOS18.6.2 arm64e configuration and complete merged
UniXNU main1918c22/available component sync from247. QcomBaseband remains
the freshly fetched main atdd0199cf. No remote scripts/workflows are reset,
and no PR/push is performed. Preserve Data128 and SystemOS; write only
changed OS bands and leave the final temporary boot running, with ordinary
and panic automatic reboot disabled for this trial.

Real GSI completion, INIT_DRIVER/INIT_COMPLETE, NAS registration, WAN/PDP
and actual mobile IP traffic remain separately required device evidence.

Host outcome: final current-source arm64e kernel compiled successfully
after adding actual DB_IN_BYTES/command weight;27-component closure has
zero unresolved targets.48MiB changed OS bands installed; Data128 and
SystemOS preserved. Final candidate is services248/boot-final.
