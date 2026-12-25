# Native22G100 planar surfaces and keyboard glyphs

Services338 still failed the user's ordinary call and CloudGame interaction. The physical IMS model reached state1/voice1/transport16, but the native call ended with unknown reason and no observed modem Dial request. No call success is claimed.

The user requires the functional order Phone10001 first, CloudGame second. Private USB input helpers now start the bottom-edge gesture at2380, recognize their phone action, and preserve real lock state. They are not public inputs.

## Display correction

The failed interaction produced994 framebuffer-allocation/row-pitch messages: a2412x1080 logical BGRA texture with4352bytes per physical row. The frontend had discarded single-plane IOSurface metadata by selecting the plain-surface bridge for fewer than two planes. It now preserves every explicit plane, while only multi-plane surfaces supply chroma metadata. The existing runtime retains its real pitch, overlap, allocation/tail and fence rules. Texture rotation/framebufferOnly/isDrawable getters now report the actual runtime descriptor instead of constant0/false, matching upstream AdrenoMetal.

## Keyboard correction

An actual CloudGame main-thread sample spends CPU in UIImageCollectImagePathsForPath from UISystemKeyboardDockController's configuredGlyphWithName callback after a real dictation-availability notification. Matching original UIKitCore disassembly first opens SFSymbols/CoreGlyphsPriority.bundle, then falls back to the system-symbol renderer. Bounded native reads confirmed its actual Assets.car and Info.plist exist, together with the larger CoreGlyphs catalog and app assets. Missing resources are not inferred.

The scoped22G100 keyboard adapter first asks the original UIKit system-symbol API with the original name/configuration. A real image is returned; otherwise the original method runs. Exact UIKit image UUID and method ABI are required. Notifications, Siri availability and all other images remain native. Installation is currently scoped to the affected CloudGame process.

## Validation

Compilation and matching native bundle construction completed. Services339 reuses the qualified338 kernel/map/boot and329 runtime, with its new frontend and userland. Device outcomes remain pending. No microphone PCM or receiver/call success is claimed. No full-system backup, test suite, benchmark or image comparison was used.

## Services339/340 device correction

339 first stopped before the OS IOMedia UUID was published. The current OS
mounted read-only with the expected UUID, and retrying the same current
image crossed that point. The intermittent root publication remains
unresolved; no filesystem corruption or userland cause is inferred.

On retry, backboardd repeatedly faulted in wrapGetInstanceProcAddr from
ash::Entry::from_static_fn at device creation, before surface imports.
The linked Rust code had not received its mandatory post-link PAC branch
rewrite in the private339 build script. This was a build omission.
340 applies the upstream rewrite (13083 BLR and2182 BR), then signs and
rebuilds the matching plugin. No older version is restored.

340 device boot reached native unlock and the Phone keypad; the repeated
backboardd PAC crash is absent in its three completed startup captures.
An authorized UI10001 attempt reached native InitializingMedia, then
libIPTelephony rejected the call because its AP IMS stack was uninitialized.
The physical modem did not return a Dial rejection: no Dial was observed.

The landscape row-pitch error remains: bounded340 metadata confirms an
unplanar BGRA surface (planes0), logical2412x1080 over physical1080x2412,
4352byte rows. Preserving explicit planes did not address this particular
case. No bounds check was removed and the issue is not declared fixed.

A native340 CloudGame snapshot reaches the real login page. Its sampled
main thread was idle (0.87seconds user CPU), so the earlier UIKit hot-path
condition is not reproduced by that sample. Further input/exit verification
is required; no login, number, password or verification code is entered.
