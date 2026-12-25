#397 native root I/O descriptor lock boundary

396 temporarily boots the unchanged final395 kernel with a new standard
HAL. The actual retained console stops after APFS selects OS checkpoint1538,
with the expected root UUID pending and no launchd. Native USB PHY/identity
mapping prerequisites succeed; the worker subsequently fails its native
startup prerequisite. No HAL has run at this stage. A bounded current-OS
read-only native APFS mount resolves the expected root UUID and reads
SystemVersion.plist and root entries. It reads502MiB on demand without a
system backup, filesystem write or Data reset. This does not establish every
iOS APFS path as healthy, but excludes a missing root or wrong selected UUID.

Source comparison with ShengUfs NativeUfsBlock::doAsyncReadWrite identifies
Pong's shared-controller lock extending across memory-descriptor readBytes
and writeBytes.397 restores the upstream boundary using a resident128KiB
per-window bounce buffer. IOMemoryDescriptor copies can enter descriptor/VM
locks, so they execute after releasing the global host queue. The window
mutex remains held across partial-block read/modify/write; declared windows
are disjoint and factory NV uses another LUN. Raw bounce/DMA payload copies
stay under the controller lock and actual completion, SCSI, residual, bounds,
FUA and DMA quarantine checks remain unchanged. No successful completion,
IOMedia or root UUID is fabricated and native mount deadlines remain intact.

The396 HAL correction, genuine395 identity/configuration, ordinary native
USB clients and synchronized explicitly requested REC path are retained.
Retire only obsolete generated393 packing files and395's duplicate packed
kernel; source kernels, maps, current395 image, all receipts and essential
inputs remain. New source kernel/map/image and on-demand namespace/runtime
installation must finish before the next boot. Host and device outcomes are
recorded separately; silent output and intermittent Power are not declared
fixed by this source change.


## Actual first397 startup

Full source kernel and fresh31-component closure/0 unresolved imports
complete. Matching native boot image builds. The on-demand OS update
commits1,683,456 bytes with237MiB of required reads, no system backup or Data
change. Temporary Fastboot Sending2.695s/Booting10.177s succeeds. Native USB
enumerates, ordinary MobileDevice paired session returns0, native syslog
start returns0 with TLS, and actual SpringBoard PID7 runs. This trial has
crossed the396 root wait. A single successful startup does not establish
repeated-boot reliability or audible playback/Power reliability. Continue
current native audio observation and leave the final successful trial running.
