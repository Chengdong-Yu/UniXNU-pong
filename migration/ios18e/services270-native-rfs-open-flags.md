# Native file-open flag correction for modem RFS

269actualfunctionalobservation: sevenEINVAL failures, phase4(nativeopen),
readwritepath2, options0xb and73requestbytes. Protocol parsing passed;
the blocker is native VFS file open, not proof of missing firmware data.

Concrete source defect in pong_rfs_open: passing O_NOFOLLOW together with
VNODE_LOOKUP_NOFOLLOW_ANY. Darwin24 vnode_open adds O_NOFOLLOW_ANY for the
latter flag, and vn_open_auth explicitly rejects the two combined with
EINVAL. Remove redundant O_NOFOLLOW, keep the stronger no-symlink-anywhere
lookup policy. Preserve path validation, root-owned isolated Data files,
real read/write/fsync results and the read-only firmware/factory-NV paths.

This defect was introduced in the new RFS adapter and is acknowledged;
it does not require weakening kernel validation or masking the error.
Retain useful legacy request compatibility and native filesystem ownership
fixes, but do not present them as resolving269's native-open failure.
Compile current kernel, fresh PAC bindings and current namespace, install
changed blocks only and boot temporarily. One short functional observation;
no new system backup, repeated captures or automatic reboot timer. Actual
file transfers/RF initialization/registration/mobiledata remain unqualified
until observed after this exact correction.

Also order MPSS startup after actual native RFS Data readiness. The
original cape driver is not autobooted; RF init can request readwrite
files immediately. Bound the wait to120seconds on the independent modem
worker with no storage/mailbox/transport lock held. Native boot and other
drivers proceed; a failed prerequisite remains a real modem startup error.

## Actual270 functional result

Finalkernelcompiled,closure27/0;319488OSbyteswritten after216MiB on-demand
reads,no backup. Fastboot Sending2.726s/Booting10.175s OKAY. One25second
check: actualRFS12reads4writes,8/3completed,643232/6bytes, noEINVAL22.
PhysicalinitializationREADY2 and ONLINE0; NAS75/75pending0,17logical/
2physicalclients. This fixes the concrete RFsoftware initializationblock.
Initialcardstatus reportedabsent. User insertedSIM and reportedcellular
pageunavailable; actualpairedregistrythenPAS/SMP2P/QRTRfalse. A short
currentstatusandRECpstorereadconfirmedmodemfailure, not a working data
connection. Next271repairsactualmissingLANexceptionpath and nativeoffline
errors, preservingRFready/TFTPfix. No fullmobileconnectivity claimed.
