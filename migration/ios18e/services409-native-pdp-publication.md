# Native PDP provider publication

This stage changes the kernel provider lifecycle and removes superseded
PDP process modifications. Six bootstrap rules still remain. It is not a
claim that the complete userland migration, cellular data or call media
works. No installation or boot was performed; services402 remains installed.

## Original consumer and upstream boundary

The selected original22G100 ApplePDPHelper initializes by matching and
opening `AppleIPAppender`, allocating its native notification port and
registering `IOGeneralInterest`. It chooses its variant from the native
PDP manager class. Its singleton can cache a failed first initialization.
Initialization does not require successful QoS, offload or dormancy calls.

UniXNU/QcomBaseband provides the native manager/Appender classes alongside
real raw-IP interfaces and QMUX. Pong retains that interface boundary and
the same MPSS owner for transport work. Upstream's blanket zero-output
success for optional Appender methods is not used: Pong has no such QoS or
offload hardware implementation. Existing unsupported errors remain.

## Kernel contract changes

Previously `bb_pdp_init()` marked initialization complete even when one of
the four interfaces failed allocation, attachment or protocol plumbing.
The native board/QMUX services were registered before the PDP services,
and a failed PDP-service allocation after `published=true` never retried.
Both could expose the native data client before its actual prerequisites.

The MPSS owner now retains each successful interface stage, reuses the
original callback lock, and retries only incomplete stages. IPv4/IPv6 and
BPF attachment must finish on all four interfaces before initialization is
complete. A failed allocation does not create a second instance on retry.
The existing bridge lock, scratch buffer and completion-call allocation
also retain completed allocation stages for a later retry.

Board, control and channel objects are prepared without registration.
The PDP manager and real Appender are then prepared. If preparation fails,
all objects in that unpublished service set are stopped/detached/released.
Preparation retries at most once per second; it does not stop boot, retry
in a tight loop, or report a modem ready on failure.

On success, the PDP manager and Appender register synchronously before
board/QMUX arrival. Matching runs outside `bbGate`. The native client owns
its original singleton, notification port and callback lifetime. Real
interfaces remain down until WAN readiness and matched WDS replies permit
the corresponding address families. No IP address, packet, SIM, radio or
registration success is fabricated.

## Removed process modifications

Deleted four ApplePDPHelper null-owner entry replacements from
`gestalt_entry18.h` (filter registration, scalar, structure and asynchronous
calls). Deleted `baseband_pdp_lifetime18.h`, its constructor, native
destructor replacement and `baseband_boot18.c` include. The source manifest
and migration matrix no longer select that header. Its now-unused
SystemConfiguration link was removed. The remaining MG revision/number
patch helper was reduced to its actual eight-byte copy-entry use.

This does not patch ApplePDPHelper from XNU. Allocation exhaustion or an
unexpected earlier native caller can still fail initialization; device
qualification is pending. Status/keyboard, firmware/number, satellite,
baseband boot/context, cellular health and IMS/call modifications remain
explicitly unfinished.

## Host results

The complete arm64e DEVELOPMENT size-optimized409 source kernel compiled
with the latest baseband object. Remaining modem/boot libraries compile
after removal. Build products and receipts are local under
`build/services409` and `logs/pong/services409`. No binding map, closure or
boot image was prepared; no test suite, benchmark, image hash or device
readback was run. Source/manifest/selection audits are recorded separately.
