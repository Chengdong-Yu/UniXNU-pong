# Native artwork cache migration and remaining call state

## Actual363 outcome

The user still reports missing Settings icons, wrong wallpaper/preview rendering and a stuck outgoing call/speaker route. A real native diagnostics IORegistry query for entry product confirms that graphics-featureset-class=APPLE9 and its original D84 fallback list are already published on the phone. Serialized363 ADT also contains them. Despite this, native CoreUI still receives an ArtworkTraits dictionary without ArtworkGraphicsFeatureSetClass.

Bounded REC reads locate the actual generated mobilegestalt cache under containers/Shared/SystemGroup/systemgroup.com.apple.mobilegestaltcache/Library/Caches/com.apple.MobileGestalt.plist:8101bytes, uid501, keys CacheUUID/CacheData/CacheExtra/CacheVersion. Its cached D84 artwork dictionary contains the model/idiom/subtype/scale/gamut and lacks the new class. Thus updating device-tree properties alone did not invalidate the generated old cache. The diagnostics relay MobileGestalt request returns MobileGestaltDeprecated, and lockdown GetValue cannot supply these private questions; neither is presented as successful validation.

## Concrete cache repair

The existing root-owned board-defaults helper has a --refresh-artwork operation invoked after native Data seeding and before original launchd. It reads only the exact generated cache path, bounded to1MiB, and requires a regular uid501 file with no writable group/other bits and no leaf symlink. It parses the native plist without interpreting or rewriting private CacheData/CacheUUID. Only a cached iPhone15ProMax artwork dictionary missing its required class qualifies as stale; before unlink it rechecks the same owned inode. The original MobileGestalt machinery then rebuilds from the currently published device tree. Preferences, user documents and unrelated caches are untouched; no backup is created. The helper is bounded and normal boot continues with a logged failure if prerequisites are unavailable.

## Call state evidence

362 crosses the previous AUTDA/PAC crash: native CommCenter survives physical Dial success, modem callID1 reaches real CONVERSATION3, then disconnect/end8/9, while the native model still records connectedNO.363 has the same user failure, and the optional flash-info override has not been observed selecting its scoped branch. It is not claimed as the established current cause. Native AUDIO0xe1 mute0x3b still returns genuine NotSupported94; no successful mute or PCM is fabricated.

364 retains the repaired x15 forwarder continuation, real CallInfo ownership and physical call-ID/initiating-UUID mapping. Bounded callback metadata now separates response, dialed, media, alerting, active, FWIM, held and end, recording actual callID, matched driver ownership, mapping existence, UUID equality and original active flag. No recipient, message or identity value is logged. The flash-info attachment result is recorded independently. These observations will determine the next state-consumer repair; actual calling/audio remain incomplete.

## New panic retained

The phone was already in REC before the requested cache-read transition. Its pstore contains a real interrupt-masked timeout:741614ns over625000ns, backboardd51/thread1240. Native360 source symbols, with its loaded/source text-exec delta0xe20000, resolve the wake path through waitq_wakeup64_thread and the original com.apple.kec.pthread into psynch_cvsignal. This is not evidence of a CP/SMMU fault. The critical-section/CPU policy cause is unresolved; the panic and panic-only REC remain enabled. No threshold or genuine error is suppressed.

## Build and installation

Native bootstrap, board-defaults and IMS library compile and sign with4096-byte pages.364 reuses the completed363 kernel/ADT/image and362 Metal implementation. On-demand OS installation committed663552 changed bytes and read258MiB; Data/SystemOS remain preserved, with no full-system backup or image readback. Startup-only observers and a temporary boot are authorized; no UI automation, dial or SMS is issued. Actual startup/cache results are appended after observation. The full call, Settings icon and wallpaper objective remains open.
