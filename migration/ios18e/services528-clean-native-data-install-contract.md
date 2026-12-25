# services528: matched clean installation and fresh Data contract

The installer no longer silently retains the old Data volume. The explicit
`--erase-data` route requires an independently created fresh empty APFS Data
image/creation record, a new actual UUID, the same observed Data window geometry
and the corresponding completed native boot package. A stale modified-system
staging plan or old-UUID kernel is rejected before device access.

`create-pong-native-data.py` creates a new ordinary sparse APFS image without
opening the prior filesystem or phone. It keeps the new volume unmounted, sets
its actual Data role using the native filesystem tool and records its observed
VolumeUUID. It checks the required4KiB APFS header and logical length, without a
filesystem image hash, signature verification, readback comparison or backup.
It must run after upstream integration and before the matching kernel build.
No Data image has been created by this source-only round.

The clean installer validates matching OS/SystemOS/new Data UUIDs and namespace
from the completed boot package plus the fresh owned-only staging policy. It
checks real REC identity, geometry, holders/mounts and the bounded mandatory
SHNGROOT directory. It writes all three filesystems, including every empty Data
byte; no old user data is overlaid. The directory is committed only after all
window writes are acknowledged and synced. Interrupted writes retain a resumable
receipt with the exact selected inputs. This does not format other factory or
modem partitions, perform a full-system backup or automatically boot.

The actual new Data UUID must be selected in kernel/layout/ADT inputs before
building; copying an ADT after compilation cannot repair an old kernel target.
The boot packager now retains the exact UUID/namespace metadata already checked
against its full kernel build. The final authorized startup remains separate.

Source/AST/contract/whitespace audit only. No constructor, formatter, compiler,
installer, phone I/O or boot has run. The complete final source/native boot audit
and upstream integration remain outstanding. IMS feature adaptation is paused.
