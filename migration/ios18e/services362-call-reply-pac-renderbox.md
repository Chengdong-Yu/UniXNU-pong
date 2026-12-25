# Dial response PAC state and native RenderBox integration

## Actual361 call progression

The user reports that10001 received the call and sent a real SMS, while iOS remained on Calling. Buffered physical QMI metadata confirms an actual VOICE9/Dial0x20 request and successful reply (result0), followed by callID1 with real states4/1 and later9. This advances beyond the former setup-only gate. Bounded current Data reads confirm SetupDone=true, SetupFinishedAllSteps=true, SetupVersion11 and the actual root-owned setup helper marker. No activation, registration, successful call state or SMS delivery is invented.

The current crash is CommCenter-2026-11-13-192334.ips: CallController queue, SIGBUS/EXC_BAD_ACCESS at the original handleVoiceDialCallResp+20, immediately after our voice_response adapter. The original22G100 forwarder's first four instructions load its retained delegate into x0, the signed vtable into x16 and its authentication context into x17. The previous absolute continuation veneer reused x16 for the branch address. AUTDA therefore authenticated the branch address as a vtable, faulted, and CommCenter restarted after the physical Dial was already accepted. This explains why carrier-side activity can coexist with a stalled native call UI.

The reviewed forwarder continuation now uses x15, unused throughout those exact forwarders, preserving x16/x17 for the original PAC sequence. The relocated null-delegate return remains correct. Non-forwarder prologues retain their existing branch form. All physical response/state fields, original initiating UUID association, retained delegate ownership, original parser/consumer and errors are unchanged. No CallKit duplicate UUID validation is bypassed and no new Dial is generated.

## Rendering

Two upstream frontend changes were still absent despite the earlier icon integration and new runtime:

- AdrenoMetal4d789e9 familyForCaller: when the immediate caller is RenderBox.framework, withhold the Apple3-and-later family path as upstream does, retaining its lower-family rendering path. All other callers keep actual runtime family answers. This is scoped to the existing native framework, not an Apple GPU identity or global capability override.
- AdrenoMetal34b5920 failed command lifetime: a command rejected locally never reaches the runtime completion path. Release that runtime command at native finish, even when the client retains the errored frontend object. Preserve its real error and serialize dependency queries with the release using the upstream runtime-handle lock. Completed GPU work still follows actual fence/cache/IOSurface publication. Trim optional held imports at completion.

The actual361 log also contains endEncoding twice and host-memory NotRepresentable import refusals. These remain real errors; no duplicate end is silently accepted and no zero/transparent replacement or untracked copy is returned. The upstream lifetime repair prevents rejected commands from retaining all recorded frame resources indefinitely. Exact import failures remain under investigation; no claim of full wallpaper/icon repair follows from this host source change.

The deployed361 Rust runtime7ef17497, compiler versions,32-bit GPU VA/no-copy rules, native174 arm64e Turnip,360 kernel and matched ADT are retained. Microphone/receiver qualification is separate; fixing the native call reply does not prove acoustic audio.

## Build and trial

Compile and sign the scoped IMS library and matching frontend/PAC boundary with4096-byte code pages. Relink the current qualified Rust archive and apply the mandatory arm64e branch rewrite. Install only on-demand current OS changes, preserving Data, Messages, working video and existing device identity. Collect startup logs only and leave the phone running; all interactive calling/rendering tests remain manual.

Actual installation and startup results are appended after completion. The objective remains open until ordinary call state/audio and actual Settings icons/wallpaper/preview rendering are qualified.

### Actual362 installation and boot handoff

The matching final IMS/Metal builds passed; the native frontend was relinked with13256 BLR/2200 BR PAC rewrites and signed with4096-byte pages. On-demand installation completed45,404,160 changed OS bytes,270MiB required reads, pending=null, with Data/SystemOS preserved and no backup. The unchanged360 kernel/ADT boot completed Fastboot Sending2.742s /Booting10.131s. Startup observation remains separate from manual call/render qualification.

### Actual362 startup observation

Three45-second USB captures completed with581,659 /133,045 /222,561 bytes. Native MobileDevice pairing/session and syslog start returned0. The actual physical IMS native model remains state1/voice1/transport14. The captured windows have no new CP/SMMU fault, MadeBeforeRecovery, deviceLost or SIGBUS marker, and the reviewed native startup log has no new CommCenter/callservicesd/backboardd crash marker. This does not exercise the repaired Dial response; ordinary calling, audio and Settings/wallpaper rendering remain manual qualification items. No agent UI/call operation or end-of-observation reboot was issued; the phone stays running.
