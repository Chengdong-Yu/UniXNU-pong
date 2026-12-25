# Selected Sheng development policy and no-camera boundary385

384's actual boot record reaches native launchd and many normal services,
then DEVELOPMENT scheduler hygiene panics in IOTimerEventSource waiting for
an IOWorkLoop gate. This is the same development measurement class that
Sheng explicitly disables on hardware: BootWatchdogPolicy.c documents the
measurement/backtrace overhead and uses mode0 for preemption and interrupt
mask timing.385 follows that user-prioritized policy. Selected11417.140.69
source confirms the same tunables and validation bits0x10000/0x40/0x1000.
The resulting0x11040 leaves Mach assertions0x800, pmap validation0x4,
process-reference tracking0x20000 and I/O timeout checks0x8000 enabled.
Actual ticket-lock timeouts, hardware faults and panic-to-REC remain.

This replaces unsupported assumptions about DEVELOPMENT latency checks;
no lock algorithms or thresholds are changed. The unchanged384 source
kernel and qualified31-component pairing are reused truthfully, with a
new matching boot ADT/command and namespace. No duplicate source build is
claimed or full-system backup made.

Sheng disables cameracaptured while there is no camera backend.385 applies
that native launch policy and deletes camera_compat18.c, its source/build/
injection/installed runtime path and preload declaration stub. Original
native camera code stays installed but unsupported capture is not claimed.
The native audio client stays absent from all port injection rules, uses
the kernel clock handoff, and requires actual speaker verification.
Remaining functional native-process adapters are tracked separately and
full hardware migration is still incomplete.
