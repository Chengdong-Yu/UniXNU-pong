# Native modem remote-file service and actual RF modules

Functional change: provide the missing TFTP-over-QRTR host service4096/v1,
using actual native VFS files. The wire protocol follows linux-msm/tqftpserv
(RFC1350/options). This is a bounded owner-thread implementation with eight
sessions,4096byteblocks,oneblockwindows,ACK/retransmit lifecycle and real
file errors. It implements reads, writes, seek, rsize, tsize, timeout and
window negotiation. Unknown options are ignored; unsupported modes/paths
receive protocol errors. No arbitrary host path is exposed.

Firmware paths map to /pong/firmware/rfs and are read-only. Modem readwrite
paths map to a private root-owned native Data directory using flat encoded
names, so caller names cannot traverse directories. Final write ACK follows
actual synchronous VFS completion. Original factory NV stays read-only.
Preserve existing Data files, initialize only missing real persist seed
files, and hold early readwrite requests until native init creates the
ready marker. File work stays outside GLINK receive callbacks and retires
actual transport ownership before reusing sessions.

Actual Pong active modem_b contains modem_pr/mcfg and four RF loadable
modules modem_pr/so/{801,802,803,804}_0_0.mbn. Those modules contain RF card
and RF initialization symbols and were not part of the previous PAS-only
input set. Stage all247originalmodem_prfiles plus modemr.jsn,13982679bytes,
and the two original small persist RFS seeds. These private inputs are
local only, not source or generated substitutes. No original partition
is written, no full-system backup/capture is created, and no calibration
or RF card parameters are invented.

Add only the matching native init and explicit RFS input staging support
in the native APFS changed-block updater. Its native fs_usage write-range
tracking remains intact. No stale APFS metadata or full-window writes.
The public TFTP protocol attribution/license is retained separately.

Keep device-proven NAS virtualization and native factory-NV access from267.
Separate generic file transfers from QMI receipt matching so TFTP opcodes
cannot be mistaken for QMI transactions. Compile final kernel/init, fresh
PAC bindings and matched boot, then install actual changed blocks and
perform one short functional observation. No repeated capture loop or
reboot timer. RF initialization/registration/data success remains pending.

Match Pong GLINK FIFO transport bounds:16KiB FIFO permits at most8KiB
including GLINK/QRTR/TFTP headers. Cap negotiated data blocks to4KiB so
large RF modules do not stop at a TooBig transmission error.

## Actual268 installation and first trial

Staging initially stopped before phone writes because a temporary APFS
mount ignored owners and newly created directories reportedUID99. Native
updater now mounts with owners enabled, preserving exact root ownership.
No unsafe UID exception was added. Actual248files13982679bytes and two
realpersistseeds installed, total15265792 changedOSbytes. Final matching
namespace added348160bytes; no full-system backup. Kernel/init compiled
and finalclosure27/0. Fastboot Sending2.696s/Booting10.175s OKAY. One
25second observation: nativeData1,service1, reads0/writes0/errors7/EINVAL;
NAS47/47pending0 andRFstillFAILED3/RF_SW1. File request compatibility
is the next defect, not a reason to fabricate file or radio success.
