# Native PosterBoard directory selection

The remaining PosterBoard storage-directory replacement is removed and
the resulting UI library compiles. No installation or boot was performed.
Six bootstrap injection rules remain; the complete migration is unfinished.

## Original storage contract

The selected original22G100
`PBFPosterExtensionDataStoreXPCServiceGlue._baseDataStoreURL:` has two native
branches. Ordinary phone storage calls `NSFileManager` for Application
Support in the user domain with creation enabled, then checks reachability.
Shared storage asks `PRSBehaviorAggregator.sharedResourcesDirectoryURL`.
The native aggregator selects its original system-container directory,
using BaseBoard's `BSSystemSharedDirectoryForIdentifier` and its native
container authorization, then appends `Library`.

The port previously intercepted this method, tested whether its result was
writable and returned a separate directory below
`/private/var/mobile/Library/Pong/PosterBoard` on failure. That constructor
also created distinct Shared and Legacy roots. It continued to run after
the native MCM lease support and unencrypted Data VFS contract were added.

The native MCM container lease implementation and original caller identity
checks are selected by the existing406 kernel patches;410 supplies native
file-attribute validation for the unencrypted volume. The normal phone
branch uses the original Foundation directory creation and validation.
These interfaces now own storage discovery. The `_baseDataStoreURL:`
replacement, image-load callback, private roots, ownership/directory helper
and obsolete directory seed entry are deleted. The original native getter
and its real creation/reachability errors remain.

No existing Data directory, wallpaper database, preference or fallback
file was deleted or moved. Native store discovery and any existing fallback
data still require qualification after deployment; compilation alone does
not prove that the user's wallpaper has migrated. PosterBoard's remaining
CoreImage adapter and BaseBoardUI cache-name adapter are separate unfinished
items, as are status selection and motion capability adaptations.

## Native status selection finding

The original display-context chain is now traced through
`UISApplicationInitializationContext`/`UISDisplayContext`, SpringBoard's
display-context categories, and `UISDisplaySingleRectShape`.
SpringBoardHome chooses a screen type from the reference size, scale and
device properties. Its specification comparator checks size and scale
exactly. The original size table includes430×932 points for the selected
D84 software profile; it contains no360×804 pair for Pong's current
1080×2412/scale3 workspace. SpringBoard uses the resulting screen type to
construct its display-edge info and exclusion shape, which UIKit then uses
for native status-provider selection.

This identifies an underlying native display-layout mismatch. The
UIKit/SystemStatusUI status hooks are still present. No internal-install
feature gate, native screen-type function or private settings archive was
modified to force a result. A native SystemStatusUI prototype archive alone
is insufficient: the domain only starts its server connection under the
original PrototypeTools install policy.

The current framebuffer already distinguishes the software workspace from
the physical panel, but its RGBA16F path accepts only a completed unscaled
GPU presentation. A larger workspace cannot simply be enabled: RGBA16F
surfaces would otherwise be rejected. Supporting a selected native software
workspace therefore requires a real scaler and completed GPU presentation
before changing display configuration or retiring the status hooks. The
physical panel, touch transport and hardware identity must remain Pong's.
No software-workspace or display-geometry change was made in411.

## Host evidence

The cleaned `libpong-ui.dylib` compiles with the selected arm64e SDK. The
410 source kernel remains current;411 changes no kernel code. Active source
and build-selection searches find no PosterBoard directory replacement or
obsolete seed path. Source syntax, manifest and migration records are
audited separately. Private original ABI findings stay local under
`logs/pong/services411`; no generated Apple ABI data enters the source
manifest. No tests, benchmark, image hash, binding map, boot image or device
readback was run.
