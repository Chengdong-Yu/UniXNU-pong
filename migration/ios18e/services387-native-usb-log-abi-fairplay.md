# Native USB log ABI and Sheng service policy387

386 reached native launchd/USB enumeration, then shut down at SpringBoard's
request. During interface deactivation the original AppleUSBDeviceMux
logger panicked in source __doprnt while reading a %s argument. This is a
real kernel abort, distinct from the outstanding lockdown startup wait.
The raw pstore and source/retained-component symbolication remain local.

The fresh22G100 binding incorrectly mapped both original IOLog and IOLogv
to source IOLog. The native Mux logger explicitly passes an existing va_list
in x1. Source IOLog instead begins a new list at its caller's stack; its
formatter consequently consumed unrelated stack words. The mapper now
qualifies both original argument setups and the actual Mux call site before
binding them to the separate source exports. It supersedes the historical
reference's mistaken name and refuses an ABI change. Native clients and log
messages remain intact; no error is hidden or success fabricated. Fresh
closure generation reports31 components and0 unresolved imports.387 reuses
the unchanged384 source kernel with the corrected fresh bindings.

UniXNU's QcomDwc3 documentation and Sheng BootWatchdogPolicy.c leave the
native USB stack/configd/lockdownd unchanged and disable unavailable
fairplayd.A2/adid. Selected22G100 supplies fairplayd.H2 for that same Mach
service role. Actual386 logs show H2 exiting after about2seconds without
serving the queued native clients.387 adapts only this unsupported-service
policy to H2 and adid, in canonical jobs and the launchd cache. Binaries,
account data, genuine cryptographic errors and native pairing/TLS remain.
FairPlay DRM, a CESM certificate and Apple activation are not synthesized.
Full-build job configuration and on-demand updates share this policy.

386's unchanged original BuiltinAudioPlugin remains in the HAL projection
and connects through AudioServerDriverTransports_IOA2 to the native kernel
Speaker/Receiver endpoints. The old Pong PCM HAL, audiomxd injection,
duplicate VoLTE startup constructor and camera prewarm injection remain
retired.386 did not show a qualified native audio client open or audible
output; native input still fails its real capture prerequisite. Restoring
the plugin is not evidence of recovered speaker or microphone behavior.

387 boot assembly and installation results are recorded separately from
actual device observations. Updates read current REC OS blocks on demand;
no system/Data backup, Data reset, automatic UI actions or USB-failure
reboot is used. Genuine panic-to-REC remains enabled. The full hardware
migration, native USB sessions and actual audio require device evidence.

References:
- https://unixnu.com/zh/porting/usb
- https://unixnu.com/zh/drivers/qcom-dwc3
- UniXNU-sheng1108068537d5396edb2c63b2f8c6f5b97b0a4bbc/package/BootWatchdogPolicy.c
- Selected XNU11417.140.69 iokit/Kernel/IOLib.cpp: IOLog versus IOLogv

Actual387: the user confirms desktop and silent speaker. The next retained
panic is a message-buffer ticket-lock timeout during normal service startup,
with the owner in log_putc_locked and a network-log waiter in oslogwakeup.
It does not repeat386's formatter argument abort. The native pairing session
is still unqualified.388 addresses the scoped log critical section and uses
the standard upstream HAL as the actual native IOAudio2 consumer.
