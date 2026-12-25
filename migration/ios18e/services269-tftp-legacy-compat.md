# Qualcomm TFTP request compatibility

268's functional file service was invoked, but actual short observation
showed7EINVAL rejections before successful opens (reads0/writes0); RF
initialization remainsFAILED3/RF_SW1. Do not claim transmitted RF modules.

Implement legacy request semantics: rsize0 means the full actual file;
unspecified seek/tsize -1 and all-ones seek remain default rather than an
invalid huge offset; zero-filled request tail carries no further option.
Support both explicit absolute and relative readonly/readwrite namespaces,
while preserving bounded path validation, no traversal/aliases, exact
native VFS reads and actual file errors. Keep4KiB blocks within realGLINK
FIFO bounds. Retain reply shape/phase metadata in the existing bounded
status, without pathname/content dumps or added capture loops.

The public tqftpservv1.1 source treats zero rsize as unlimited. Local
actual Pong firmware constants name /readwrite/server_check.txt and
/readonly/firmware/image/modem_pr/so/%s, with801_0_0.mbn; the staged248
original files cover those readonly module paths. No firmware code is
changed. NativeData readiness and seed contents are actual, not synthetic.

Compile final current arm64e kernel, fresh native bindings, matching
namespace through native APFS changed-block writes, then one short
functional observation. No full backup, factory NV write or reboot timer.
Actual RF initialization/ONLINE/registration/WDS/mobiletraffic still
require qualification after the protocol correction.

Actual269: kernelcompiled,closure27/0,327680changedOSbytes after257MiB
on-demandreads,no backup. Fastboot Sending2.700s/Booting10.177s OKAY.
One25second capture showed protocolphase4/nativeVFSopen, pathkind2,
73requestbytes/options0xb and7EINVAL failures. No files transferred.
This directs270to the actual conflicting vnode-open flags; compatibility
changes alone did not fix RF or mobile data.
