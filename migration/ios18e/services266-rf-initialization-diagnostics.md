# RF initialization and actual modem diagnostics

265 restored NAS responses but actual DMS ONLINE52 includes fail_reason1:
RF software initialization failure. Both physical PDC configurations are
active, primary USIM is READY and no subscription hold is reported. Keep
NAS response virtualization and investigate actual RF initialization.

Read DMS GetDeviceStateInfo7c. The public modern Qualcomm wire schema
uses optional TLV10/u32 initialization state and11/u32 failure reason.
Missing/unsupported fields remain unknown. Remove the ineffective
OFFLINE/LOW_POWER recovery that264/265 physically rejected; retain actual
ONLINE intent and the real modem error.

Add bounded DIAG transport using linux-msm/diag's public QRTR protocol:
service4097 raw instances0/control,1/command,2/data. The host advertises
only implemented control/data handlers; the command endpoint must come
from actual discovery. Negotiate only actual feature exchange, command
reply, raw-command framing and QRTR sockets. Do not advertise DIAG IDs,
common masks, log buffering, STM or other unimplemented features. Once
physical features agree, issue one read-only VERSION command and record
only reply shape. No arbitrary command, NV write, calibration change,
blanket mask or fabricated diagnostic result. Failure is optional and
must not prevent modem/system startup.

Record distinct missing host-service lookups and the actual GLINK
unclaimed-channel names, bounded by existing tables. This exposes missing
host dependencies before selecting a new service implementation. Avoid
reprinting already captured registration transactions on every snapshot.

REC functional metadata inspection: original persist remains read-only;
its mpss RFS directory contains only server_check.txt, shared contains
server_info.txt. No original partition was written or copied. This alone
does not prove absence of all RF calibration inputs.

Compile current source arm64e, derive fresh bindings and stage the matching
namespace using native APFS write requests and on-demand REC reads. No
full-system backup, reboot timers or network-success substitution. Device
qualification remains pending until actual boot and diagnostic replies.

## Actual266 result

Kernel compiled and native closure27/0. Committed323584 OS bytes after
250MiB on-demand reads, no backup. Temporary Fastboot Sending2.693s/
Booting10.130s OKAY. User asked to stop repeated capture: the four-window
observer was terminated and only its first45second capture retained.
Physical DMS GetDeviceState7c confirms initializationFAILED3/reason1RF_SW.
Actual DIAG control and command endpoints exist, but a short variable
feature mask was locally rejected (invalid1), so no VERSION success.
Unclaimed GLINK names are LOOPBACK_CTL_MPSS,modem_apps,DATA1..4,DATA11;
no missing-host specific lookup observed, unrouted2. NAS47/47pending0.
These observations do not authorize fabricated RF/calibration success.
