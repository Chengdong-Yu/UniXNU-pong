# Compressed image layout and364 boot regression

## Actual failure

The user reports that364 shows a grey wallpaper, empty signal presentation, SpringBoard respawns/spinner and then panic. Native startup records repeated SpringBoard SIGBUS. The latest same-boot crash is SpringBoard-2026-11-13-202554.000.ips, KERN_PROTECTION_FAILURE on a protected ImageIO guard page, from CoreGraphics CGImageTextureDataGetOffsetWithBlock into QuartzCore CompressedImage/new_image/copy_image/prepare_contents. This is a different fault from the repaired native Dial-reply AUTDA failure. Pstore also retains another interrupt-masked timeout686458ns over625000ns in backboardd/pthread wake processing. That kernel critical-section issue remains unresolved; no panic check/threshold is disabled.

The actual regenerated MG cache is8251bytes, uid501, CacheData5922bytes and42 CacheExtra entries. Its D84 artwork dictionary now contains GraphicsFeatureSetClass=APPLE9 and GraphicsFeatureSetFallbacks, confirming that native regeneration did ingest the actual363 product registry. This also reveals a bug in364: its stale-field check used ArtworkGraphicsFeatureSetClass rather than the actual cached GraphicsFeatureSetClass. It could therefore invalidate the cache on every subsequent boot. No complete-system backup or Data reset was performed.

## Preserve the cache and repair metadata precisely

365 removes whole-cache invalidation. The existing pre-launch helper now reads the current product-description and graphics-feature-set strings through native IORegistry. It bounded-parses the actual owned501 regular cache into mutable containers, locates only the matching artwork dictionary, and atomically merges its two GraphicsFeatureSetClass/Fallbacks values. Native opaque CacheData, CacheUUID, CacheVersion and every unrelated capability/preference remain unchanged. An already matching cache is a no-op. The helper never fabricates an Apple GPU capability or rewrites the private cache blob. The public helper build now links IOKit explicitly.

## Full missing upstream texture layout

Despite earlier image integrations, Pong still implemented only an uncompressed,2D,single-mip NBTextureLayout. Current UniXNU AdrenoMetal4d789e9 contains an additional complete DVMLinearTextureLayout and its texture construction/lifetime path.365 ports that implementation: ASTC/ETC/EAC/BC block sizes, ceiling block rows/columns, level/depth/slice chains, the DroidVM linear watermark, layout copy/upload methods, and the actual texture-associated source-memory deallocator. Only the optional upstream DetailSpan instrumentation is omitted from its destructor; the original deallocator and ownership remain.

Compressed private texture construction follows upstream: a genuine runtime Shared texture is allocated, every mip/slice is uploaded through real texture replaceRegion calls, and the source deallocator is retained until texture release. Invalid/unsupported runtime allocation still returns its real failure. Uncompressed textures and IOSurface imports retain Pong’s existing actual host-page import, ownership, cache and fence contract. Ordinary IOSurfaces are not replaced with detached copied images. This fills a concrete missing method path in the stack implicated by the current compressed-image crash; host compilation alone is not proof of a rendered fix.

365 retains362 RenderBox family selection/local-refusal resource retirement,361 runtime7ef17497 and the actual native174 arm64e Turnip. The kernel and D84 graphics ADT remain363/360, with27-component zero-unresolved closure. Native calling/receiver/microphone remain incomplete; Apple AUDIO mute NotSupported94 is not turned into success. Callback identity metadata from364 is preserved for the next actual manual call.

## Build and device results

The Metal frontend/PAC boundary and corrected cache helper compile for22G100 arm64e. Mandatory Rust indirect-branch rewriting and4096-byte signing follow the final link. Install only actual native APFS changed blocks, without backup or Data reset. All interactions remain manual, startup logging only; leave the final phone running. Append actual installation/startup outcome separately. The goal remains open for native call state/audio, Settings icons and wallpaper/preview rendering, plus the real kernel interrupt-duration failure.

### Actual365 observation and user result

Installation completed45326336 changed OS bytes,252MiB on-demand reads, Data/SystemOS preserved and no backup. Temporary boot Sending2.692s/Booting10.176s succeeded; three45-second CDC captures and native paired syslog completed. The reviewed native startup log has no new CGImageTextureData/SIGBUS marker or SpringBoard signal-crash loop. This is bounded startup evidence, not proof of full rendering or kernel stability. The previously captured real IRQ-duration panic remains unresolved.

The user now confirms that an outgoing call proceeds normally and displays the actual elapsed call duration. They still hear no audio and see no microphone indicator. This qualifies a native calling state progression improvement; it does not qualify receiver audio, microphone PCM or modem voice media transport. Current actual paired PongAudio still reports1004 capture completions/48000 samples but zero nonzero samples, qualification false. The input remains unpublished, correctly. Actual call media upload/downlink and hardware microphone/receiver remain the active next work.
