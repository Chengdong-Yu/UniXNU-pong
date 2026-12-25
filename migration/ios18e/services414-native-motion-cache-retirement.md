# Native motion configuration and snapshot cache414

The original CoreDuet event resource controls monitor creation. Its native
parser reads the event's Platforms array; the monitor manager checks platform
eligibility before resolving or constructing MonitorClass. Pong has no
implemented motion-activity source. A bounded native configuration step now
sets only MotionState's Platforms to an empty array, preserving its declaration
and every other event. Both native preparation and the later REC updater
select this configuration. The original CoreMotion API and location service
remain unmodified; no sensor or motion event is synthesized.

This replaces the contextstored-only isActivityAvailable method substitution.
The obsolete UI wrapper source, its duplicate cellular constructor call and
contextstored bootstrap target are removed. The remaining library contains
only the outstanding cellular and Settings icon adaptations.

The native snapshot cache also already handles failed persistence. Its read
path tries CPBitmap and surface data, then calls PosterBoard's real generator.
That generator checks the original snapshot URL and reads the actual image.
The native cache retains the image in memory and completes the request even
when moving the temporary file to the persistent cache name fails. Missing or
unreadable source images still fail normally. The earlier native MCM/VFS
replacements supply the actual storage interfaces used by this path.

Delete the BaseBoardUI filename trampoline and hashing source, build and
manifest entries. PosterBoard no longer has any target in the UI-library
bootstrap rule. Existing cache and snapshot files are preserved. Oversized
native keys can still fail persistent caching, so these entries may need to
be read again after process termination. This retirement does not claim to
fix the native persistent filename limit or prove wallpaper rendering.

The remaining arm64e library and reduced initializer compile and sign. The
native motion resource is prepared from the actual22G100 declaration as a
local build artifact; it has not been applied to any filesystem on the phone.
The412 kernel and complete matching protocol4 Metal bundle remain current.
There are still five injection rules and fourteen source files with patch
sites: Settings icons and cellular/health/boot/IMS remain unfinished.

No install, boot, Data modification, image verification, benchmark, test suite
or interactive phone action was performed. Actual source-image loading,
wallpaper rendering and native event selection remain device-unqualified.
