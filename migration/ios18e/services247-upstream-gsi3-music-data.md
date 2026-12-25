# Full upstream source sync, actual GSI3.0 QoS and native Data music import

## Upstream

Merged the complete UniXNU main tree through1918c22 into the existing Pong
core branch (merge37a45d0), preserving the native22G100 profile and Pong
component. All available changed component pins were merged and aligned
(c861683). QcomBaseband was fetched again: main remainsdd0199cf.
The source/workflow changes in the upstream repository are retained; no
device-repository CI/workflow or user build script is reset or replaced.
The new Darwin26/macOS policies remain in their own OS profile; this
22G100 phone keeps Darwin24 ABI, native4K, Pong firmware and board addresses.

The declared upstream AppleKeyStoreState pin6ff4f11d is unavailable from
its remote. Fetch reported `not our ref`. Its available actual main
58e5461 is merged and explicitly selected instead. No missing source is
invented. Updated sources include Adreno7407487f72, AdrenoMetalc68f9a1,
ArmCpu16040839, ArmDTPlatform6efa85bb, DarwinBoot8544957, framebufferd711e8c,
RamBlock60a54ce, SoftwareAES6354bd7 and XnuPrelink8f4f386. The existing
Pong GPU/Metal frontend and A730 policies remain adapted device code;
syncing upstream references does not qualify every new macOS API on iOS.

## Actual246 outcomes and next repair

The user confirmed Settings and Phone now open. Actual three bounded USB
captures contain no CommCenter SIGABRT; pairing remains available.
The real native TLToneManager log confirms the requested track was selected.
Full mobile data remains unavailable. The physical modem stays OFFLINE3,
and the new real command fence times out instead of advancing IPA setup.

The original NothingOSS GSI3.0 table puts command channel QoS at context
offset0x48. The earlier Pong code wrote the older0x5c location, now
scratch4, leaving the actual fetch QoS unconfigured and corrupting scratch.
Write the actual escape-buffer/threshold policy at0x48, read it back, and
clear the full native scratch bank0x4c..0x70 before START. Keep event,
descriptor, real completion checks, distinct SID5c0 ownership and retained
DMA on error. Add bounded real RP/WP/fetch/QoS/GSI error diagnostics for
failed commands. Never turn a timeout into SRAM/init/packet success.

## User music

Build a scoped native22G100 mobile helper with the actual LocalStorage
application-group entitlement. Resolve its real native MCM/group URL and
copy only the explicitly supplied MP3 into `File Provider Storage/Music`
on Data. This is the Files app's On My iPhone storage, not a guessed UUID
folder or an OS-only audio resource. Keep existing files and fail on
unexpected aliases, owner, source type/extent or missing native container.
The helper runs separately from the UI and does not block launchd startup.
The private audio payload stays outside Git; only the importer is source.

Source compilation, real command completion, native SIM state and packet
connectivity are recorded separately. INIT_DRIVER/INIT_COMPLETE, WAN DMA,
PDP and actual IP traffic remain required for cellular-data qualification.
Only changed OS bands are installed. Preserve Data128/SystemOS, native USB,
WiFi, brightness, audio, Glyph, the requested ringtone and lock-audio policy.
No reboot timer, automatic return to REC, PR/push, benchmark or image audit.

Host result: current-source arm64e kernel built with returncode0; actual
27-component closure has zero unresolved targets.64MiB changed OS bands
installed. Fastboot Sending3.744s/Booting10.175s OKAY; native CDC returned.
Device completion/registration and native Data import remain under observation.

Follow-up:247 native LocalStorage import failed (exit3). The user clarified
a direct Data/USB copy. Services249 repaired native afcd and uploaded the
original4471296-byte MP3 successfully over paired USB AFC. Do not describe
the failed247 container import as successful. The actual destination is
Data /private/var/mobile/Media/Music, not a fabricated Files-provider domain.
