# Native CoreImage device contract413

The UI adapter no longer replaces CoreImage's explicit Metal context factory
or substitutes a CPU context when that factory fails. Original22G100
CoreImage creates its command queue from the supplied standard Metal device,
then obtains texture limits, compute resource limits, IOSurface alignments,
buffer size and shared/dedicated memory through that device's native methods.
The current Pong frontend/runtime already supplies these interfaces. Actual
queue, allocation, compilation and rendering failures remain native results.
No original framework method or executable page is modified for this path.

The cleaned arm64e UI library compiles and signs. The previously completed412
kernel and complete protocol4 Metal bundle remain the current display inputs;
this retirement requires no further kernel or frontend change. Device context
creation and wallpaper output remain unqualified while deployment is held.

A different native path still needs work. MobileIcons' original Lanczos
scaler creates a default CoreImage context. That default creation requires
actual Apple2 family support, while explicit device creation uses a separate
path. The remaining Settings icon replacement bypasses that choice. It has
not been declared migrated: claiming a supported family without implementing
its missing runtime features would not replace the native contract.

BaseBoardUI also directly percent-encodes the full poster cache key into a
filename; captured original errors show this exceeding the filesystem's
component limit. Its injected cache-name rewrite still remains. Moving the
same rewrite to XNU is not an acceptable replacement. Motion and cellular
process adaptations remain separately tracked.

Five bootstrap injection rules remain. This is a source retirement and ABI
inspection record, not completion of the migration. No installation, boot,
interactive phone action, test suite, image hash or readback was performed.
