# Native VFS contract for unencrypted Data

The complete410 source kernel and the cleaned UI library compile. This is
source migration only: no installation, boot, Data write, image hash or
device verification was performed. Six bootstrap injection rules remain,
so the overall migration is unfinished.

## Sheng implementation and selected semantics

UniXNU-sheng implements `owner-dataprotect` in the VFS `VNOP_GETATTR` and
`VNOP_SETATTR` boundary, in
`patches/xnu-12377/zzzz-sheng-ipados27-bringup.patch`, inspected at revision
`1108068537d5396edb2c63b2f8c6f5b97b0a4bbc`. It addresses a concrete
native contract: unencrypted APFS returns class0 and does not retain the
protection class requested by PosterBoard. Native PosterFoundation asks
for `NSFileProtectionNone` (class D), reads it back and rejects the store
when the answer does not match. The earlier Pong adapter removed that
property from validation dictionaries in the native process.

The selected Darwin24 patch adapts Sheng's VFS boundary and xattr mechanism
to the actual source API. It applies only when explicitly enabled, on
writable APFS volumes without `MNT_CPROTECT`, for regular files/directories
in a Pong development kernel. Read-only or content-protected volumes retain
their original behavior. The boot builder selects `owner-dataprotect=1`;
the default command remains880 ASCII bytes within DarwinBoot24's1023-byte
limit. Overrides remain subject to the existing command-line bound.

An untagged file on this unencrypted volume reports class D, the native
no-additional-protection state. An explicit D/default request persists the
D metadata in `com.unixnu.dataprotect-class`. Native authorization remains
outside the VNOP wrapper, including the existing `F_SETPROTECTIONCLASS`
write-access check. Filesystem/xattr errors propagate, malformed metadata
returns an error, and allocation failures are not converted into success.

Pong currently accepts only D and the volume's default request. It returns
`ENOTSUP` for stronger classes: an xattr alone cannot supply encryption,
lock-state access control or key-erasure guarantees. This limits the
metadata emulation from the upstream implementation to the protection
state this volume actually provides. It does not enable content protection,
advertise an encrypted volume, or create keys. More capable classes require
an actual filesystem/key lifecycle implementation.

## Retired process modifications

Deleted the three PosterFoundation NSURL category replacements for single
resource validation, recursive validation and recursive updates. They no
longer remove `NSURLFileProtectionKey` from the caller's dictionaries.
Deleted the injected directory/version walk and its protection setters,
plus the `dataStore` getter replacement used only to retain/log an error.
The original native storage accessor, resource checks and recursive file
attribute operations run directly against the VFS interface.

The remaining `_baseDataStoreURL:` directory fallback is still present and
explicitly unfinished. Original shared storage uses
`PRSBehaviorAggregator.sharedResourcesDirectoryURL`; the nonshared branch
uses native Application Support discovery. Existing fallback data has not
been deleted or moved. Cache filename, rendering, motion and status-provider
adapters also remain; they are not replaced by this VFS change.

## Host evidence and limits

The selected patch series includes the new native-unencrypted-protection
patch. The full DEVELOPMENT arm64e source build returns0 and compiles a new
`kpi_vfs.o` after applying it. The matching UI library compiles after source
retirement. Build records remain local under `build/services410` and
`logs/pong/services410`; no binding map, closure or boot image was prepared.
Source syntax, manifest and active-reference audits are recorded separately.

The active installation receipt remains services402 with no pending update.
Host compilation does not establish native PosterBoard storage recovery or
wallpaper output. Protection semantics and original consumer behavior still
require later device qualification after the remaining migration and audit.
