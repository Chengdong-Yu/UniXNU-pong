# NAS receiver confirmation policy and native screen idle

Goal: enable actual mobile data; remove tap-to-wake and forced always-on.
260matched physical QMI responses were consumed but NAS still stops at
pending10. Other services continue. Request RESUME for every actual NAS
packet instead of only the fifth, retaining the same10-credit cap and
real ACK/response retirement. A blocked fifth operation cannot withhold
confirmation of other actually consumed messages. No timer-based credit,
fake request result or fabricated registration/data packet is allowed.

Remove the separate touch-wake consumer and synthetic power events;
discard offscreen contacts while keeping native digitizer/input behavior.
Delete preventIdleSleep300seconds, automatic screen-on/unlock callback,
and retire SBDisableAutoDim from the native SpringBoard preference.
Keep physical power/volume HID and the user's native auto-lock policy.

Compile current kernel/UI, derive native bindings and stage the single
matchingUI library plus actual firmware namespace. Read currentOS blocks
on demand and commit actual native APFS writes, no system backup. Boot
temporarily, inspect live NAS/radio/WDS and screen-override removal. Goal
remains active until mobile-data use and both screen requirements are
observed; source removal/build success alone is not completion.

## Actual261 trial

Full native kernel/UI compiled; native closure27/0. Committed634880 OS
bytes using on-demand native APFS writes (247MiB read, no full backup).
Fastboot temporary Sending2.693s/Booting10.178s OKAY. Four45second USB
captures completed and native pairing/session/diagnostics returned0.
Actual SIM application reached READY7 and ICCID/IMSI reads succeeded;
DPM/WDA rawIP2/QMAP5 and physical IPA handshake stayedready. NAS still
reached outstanding10; an explicit post-READY ONLINE request returned
DeviceNotReady52. No registration/IP success is claimed. Actual native
ABM paths stat0 and boot-ready persisted, while NAS45/4f timeouts cause
repeated radio-context teardown. This policy did not resolve the fault.
Screen overrides were removed from deployed UI; physical tap/idle behavior
has not yet been independently observed. Explicit REC used only to stage
the next candidate; no ordinary/panic reboot timer.

Bounded actual Data preference read inREC after264 confirms
SBDisableAutoDim is absent from com.apple.springboard.plist. Actual261
USB showed native touch mode transitioning1→0. Tap-to-wake consumer and
automatic screen-on callbacks are absent in deployed source/UI; direct
physical behavior still needs observation and is not inferred from prefs.
