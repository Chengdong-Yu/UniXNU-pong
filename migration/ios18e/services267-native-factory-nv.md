# Native factory-NV access for the actual modem

RMTFS previously loaded host-exported NV input files. Connect it to the
current original partitions through the native Pong UFS owner instead.
REC metadata on this phone places modemst1/2,fsg,fsc on SCSI LUN5 (sdf),
4096-byte blocks and8192blocks total. Sizes are3MiB/3MiB/3MiB/128KiB.
The metadata query did not copy or modify any original partition.

Native UFS now permits readiness, capacity and READ10 for this exact NV
LUN. Its WRITE10 and SYNCHRONIZE CACHE permissions remain LUN0 only.
Discover four exact GPT labels after validating native capacity, header,
entry bounds and CRCs. Reject missing, overlapping or unexpected extents.
Export only partition-indexed, bounded reads; no arbitrary-LBA or NV write
API. All commands use the existing lock/DMA owner and retain actual
completion/error handling. Yield between completed128KiBtransfers so
normal filesystem requests can progress without sharing active DMA.

RMTFS prefills its boot-session RAM view from those actual partitions.
Its modem writes still update RAM only. If the available physical source
fails, return the actual failure; never substitute an old export. The
old file input remains only for builds without this native-UFS interface.
This removes stale host exports from the deployed modem dependency chain
and implements actual native access; RF initialization/network success
still requires device evidence.

Correct DIAG feature negotiation to accept the actual variable-length
bitmask rather than requiring at least4bytes. The peer offered a shorter
mask in266, which made the local transport reject its feature message.
Capabilities still intersect only implemented flags. This correction
accompanies the functional NV backend, not a separate diagnostic trial.

Compile current arm64e source, derive fresh bindings and stage only the
matching namespace using native APFS changed-block writes. No full-system
backup. Per the latest user steering, perform one short25second functional
observation instead of the previous four45second capture loop. Leave the
phone running; no automatic reboot timers. Qualification is pending.
