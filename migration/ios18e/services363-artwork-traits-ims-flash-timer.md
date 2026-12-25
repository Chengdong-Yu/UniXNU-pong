# D84 artwork traits and originating IMS conversation state

## Actual362 evidence

The manual362 test still stays Calling, with speaker selected and unable to turn it off. The same CommCenter PID79 survives the successful physical Dial and native callbacks, so the previous forwarder PAC crash is crossed. Physical modem callID1 transitions through4/1/5/3 and8/9; real3=CONVERSATION does not by itself establish audio. Native CallModule accepts the request, while its CallKit model later records connectedNO/endedYES. Apple AUDIO service0xe1/SetMute0x3b returns actual NotSupported94; this unsupported Apple audio control is not acknowledged falsely.

## Native flash-info gate

The original22G100 physical CONVERSATION branch for MO calls queries libCommCenterCommandDrivers+0x143b8. Its exact image UUID is f8323525e32639978a6cdcab95edcfac; the native code reads the carrier key SupportsFlashInfoCallTimer. When true, Eureka deliberately postpones active state and emits alerting while waiting for an additional FWIM indication. The current modem bridge has no equivalent flash-info/first-media integration. A static inspection of this branch establishes a possible remaining gate; actual scoped runtime selection is recorded separately.

The scoped query adapter retains the original query/result for every unrelated driver, subscription and call. It withholds this unsupported optional timer only when slot1 is the retained physical driver, its actual native IMS owner is alive, and a real successful outgoing Dial reply has already associated a real callID and its initiating UUID. This lets the original parser take its normal active path on an actual CONVERSATION indication. No successful call state, UUID, PCM, activation or carrier response is manufactured. The362 x15 continuation fix and native CallInfo ownership remain intact.

## Actual CoreUI resource omission

Current native CoreUI logs from Preferences, MobilePhone and widget processes repeatedly reject ArtworkTraits because kMGArtworkGraphicsFeatureSetClass is absent. The dictionary contains the selected D84 idiom/scale/subtype/gamut, but no graphics class. This is a concrete resource-selection failure, independent of whether the Metal plugin can be opened.

Read-only parsing of the original same-build D84 DeviceTree.d84ap.adt shows /product graphics-featureset-class=APPLE9 and graphics-featureset-fallbacks=APPLE8:APPLE7:APPLE6:APPLE5:APPLE4:APPLE3:APPLE3v1:APPLE2:APPLE1:GLES2,0. These were omitted from Pong’s D84 ADT. The selected software identity now carries both exact resource-variant strings, and the ADT emits them. These are CoreUI catalog selectors, not physical GPU identity/capabilities: actual Metal supportsFamily and resource limits still come from the real A730/runtime. The original resource fallback chain is retained instead of inventing missing icons or swapping in another device’s GPU table. UniXNU’s native profile uses the same graphics-featureset-class/fallback mechanism for its own selected software resources.

The existing current Sheng iconservicesagent account, executable, Mach endpoints, FORCE_SOFTWARE_RENDERER0/CI_ENABLE_METAL_GPU0 policy, global GPU access and full applicable limits/cache/CI stitching integration remain. Historical software-only rendering and lite2 suppression are not enabled. Existing native Metal pipelines, physical fences, cache maintenance and IOSurface errors remain authoritative. The user’s request for actual icon/wallpaper rendering is not satisfied merely by these fields being present.

## Build and qualification

The new363 boot reuses the completed360 source kernel and exact27-component/zero-unresolved closure, regenerating its ADT/resource metadata. Native IMS library compiles and signs with4096-byte pages.362 Metal frontend/runtime and all working Messages/video behavior are retained. The current boot’s exact baseband preboot namespace is staged with the on-demand native OS updater; no full backup, Data reset or stale metadata overlay is used.

Device installation/startup and actual ArtworkTraits answers are appended after observation. Calling/audio route and Settings/wallpaper/preview remain manual qualification items. No automatic dialing, app launch, taps or other interactive action is issued.
