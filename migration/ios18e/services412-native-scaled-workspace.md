# Native scaled workspace and status-hook retirement

The full412 source kernel, matching Metal discovery plugin, cleaned UI
library and remaining scoped runtime compile; the complete keyboard
injection library is retired. This is source
and host compilation work. No installation, temporary boot, Data write or
device qualification was performed. Five bootstrap injection rules remain;
the complete migration is unfinished.

## Real display provider and standard frontend

The previous scanout contract accepted only a source matching the physical
1080×2412 panel. RGBA16F could not enter the CPU BGRA compositor; a larger
native software workspace therefore had no working presentation path.

Own scanout protocol4 now carries actual source dimensions in the existing
48-byte frame record. The40-byte mode still describes the immutable firmware
scanout. Kernel validation bounds source dimensions, pitched memory extent
and ownership before offering its retained mapping. The full-workspace
framebuffer path uses `fWidth/fHeight` for its source, while the physical
panel remains `fPanelWidth/fPanelHeight` from PE video. Cropped/multilayer
operations retain their existing composition or unsupported-result paths.

The matching standard Metal presenter imports the actual pinned source and
output buffers. For different dimensions it submits a GPU kernel with
pixel-center sampling, clamped bilinear interpolation and the existing
half-to-SDR code tables. Filtering is in SDR code space, with independent
horizontal/vertical transforms filling the physical panel. It is not an
HDR/color-calibration claim. Exact-size presentation keeps its existing
copy/conversion pipelines.

The scaler bounds coordinates before sampling; memory offsets use64-bit
arithmetic. Source dimensions, row pitch, allocation size and output extent
are checked on the host as well. Source mapping generations, the bounded
three-surface pool, sequence-matched completion and DMA quarantine remain.
Only an actually completed command reports scanout success. A command not
submitted does not acquire a successful fence; failed/uncertain submitted
work keeps its backing and cannot race CPU output.

The owned `scanout_scale.ll` is assembled to AIR and its helper functions
inlined at build time. Reflection describes the32-byte parameter struct.
`scripts/pong_scanout_shader.py` generates the header embedded in the plugin,
and the normal plugin builder invokes it. The unchanged arm64e Rust bridge
is reused; no native iOS program or method is modified by this renderer.
This retains the user-prioritized Sheng/UniXNU Metal frontend boundary.

## Native software geometry

The selected original screen-specification table has a430×932-point D84
entry and no360×804-point entry. The board profile now explicitly selects
a1290×2796 software workspace at scale3, matching its existing D84 artwork
subtype2796. The boot builder sets `fbwidth/fbheight` from this qualified
profile; its default command is907 ASCII bytes within the1023-byte ABI bound.
The selected artwork scale and workspace must agree, and an unreviewed
profile change is rejected.

The real panel allocation, physical display timing, board identity and
Goodix report geometry remain1080×2412. Only the render workspace changes;
the real scaler maps it to the panel. Physical touches still use the native
HID/display transform. Aspect-ratio and native interaction behavior require
device qualification. No phone action was performed to infer those results.

## Retired native-process modifications

Deleted all UIKit/SystemStatusUI status adapters from `ui_compat18.c`:
provider subclasses and reference-scale methods; factory replacements;
native selector/prepare code trampolines; prepare/layout method changes;
fallback-object repair; diagnostic-item suppression; delayed view walks;
and the associated UUID/address/boot-option machinery. Original native
display-context, exclusion-shape and provider selection now consume the
selected software workspace. No status getter or instruction patch was
transplanted into XNU.

The keyboard adapter's `keyboardWithName:screenTraits:` replacement and
its keyplane-tree inspection/Truffle-to-baseline substitution were deleted.
The original factory now sees the matching native workspace and original
resource family. Actual numeric-keyboard operation remains unqualified.

The remaining glyph replacement was found redundant with the original
selected UIKit method. `configuredGlyphWithName:` first performs its native
bundle lookup, then calls `_systemImageNamed:withConfiguration:` when that
lookup returns no image. Its fallback delegates to the same implementation
as public `systemImageNamed:withConfiguration:`, with private symbols also
allowed. The injected method merely tried the public form before the native
method. The original fallback already supplies those public symbols.

Deleted the complete `native_keyboard18.m` source, library build entry,
preparer selection, bootstrap rule and source-manifest path. The eventual
updater retires `libpong-keyboard18.dylib`; retired-input rejection prevents
an old build directory reinstalling it. The current initializer compiles with
five rules and the current build output contains no keyboard injection.
No native symbol-renderer function was patched in the kernel.

Motion, CoreImage creation, cache filenames, icon scaling, modem
firmware/number, satellite/health, boot/context and IMS/call-model process
adaptations still require migration. The five bootstrap rules are not a
claim of five isolated patches: each remaining site is inventoried.

## Host evidence and deployment boundary

The full DEVELOPMENT arm64e source kernel returns0, including the latest
scanout object and native framebuffer patch. The scaler AIR assembles and
the current Metal plugin compiles, links and signs against the existing
matching22G100 bridge. The cleaned UI library, five-rule initializer and scoped runtime compile.
An intermediate runtime build caught a tuple left after removing its first
entry; the corrected final build completes.
No test suite, benchmark, image hash or device readback was run.

Build products and receipts remain under `build/services412` and
`logs/pong/services412`. A complete current Metal bundle is assembled through
the public plugin builder, with the unchanged matching bridge/Turnip inputs.
Their supplied signatures and modes are preserved; only the newly linked
plugin is signed. The initial attempt to re-sign an unchanged dependency
reported a macOS signing-subsystem internal error; the final recipe and
bundle build complete successfully.

The plugin build receipt records protocol4, and its required files and
metadata pass the source-contract preflight. The preparer and REC updater
reject older/incomplete presenters before target filesystem access. This
uses build metadata, without image hashes or device readback. The inspected
PongAdreno/PongMetal source heads are `5bc6f4c`/`0b3b34a`, with the current
working-tree changes applied. Required upstream component/patch references
and the local source implementations were consulted.

No map, closure or boot image was prepared; no installation or boot ran.
The installed receipt remains402 with no pending update, and a read-only
ADB5038 query observes recovery. Native scaled output, status bars and
keyboard behavior remain device-unqualified during the deployment hold.
Only superseded, never-deployed407 standalone kernel products were retired
with a local receipt after412 compiled; source, build records, the current
kernel and deployed inputs remain available.
