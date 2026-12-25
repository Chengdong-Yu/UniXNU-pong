# Standard audio client and bounded text mirror388

The user confirms387 enters the desktop but its speaker is silent. It later
panics on the message-buffer ticket lock: the owner is in log_putc_locked
through putchar; a network structured-log sender waits in oslogwakeup. This
is separate from386's corrected IOLogv/IOLog import error. Original lock
thresholds and panic recovery remain intact.

388 formats only the optional os_log text mirror outside that ticket lock,
using the original kernel-log formatter and its pointer/privacy behavior.
The mirror uses a768-byte stack buffer; the critical section performs at
most two bounded copies into the existing circular buffer. It contains no
formatter, allocation, replay scan or console IO. Structured unified logs,
real errors and fatal panic handling remain. Contention still uses the
existing dropped-message counter. This is a scoped logger implementation
change, not a general lock bypass or a fabricated completion.

386's native-client assumption was incomplete: the matching original
BuiltinAudioPlugin contains configForMic/HPMic/exclaves device configuration;
copying it into the HAL view alone did not open the current Speaker endpoint.
387 has no qualified native IOAudio2 client-open/PCM result. The original
bundle is preserved for the OS, but is not claimed to provide this route.

Following the user's priority for Sheng's required HAL boundary,388 adapts
its standard AudioServerPlugIn properties/lifecycle to the selected native
IOAudio2 client ABI. The bundle discovers the real Speaker provider, opens
its original-style UserClient and maps only its owned status/S16 PCM ring.
The kernel owns native gain/mute, host clock, route/start/stop, Q31 conversion
and the actual TFA9873/AudioReach DMA completions. Standard HAL format
conversion and timestamp callbacks stay at the upstream user boundary.
Only output is exposed; microphone capture is still unqualified. Hardware
capture errors are retained, without silent fake input or a microphone claim.

No library insertion, native method replacement, import rebinding, C++ throw
hook, diagnostic shared page or process observer is included. The new bundle
is a normal audio plugin consumed by the unchanged audio server. The previous
custom PongAudioUserClient source/class/property is deleted before boot;
native IOAudio2 is its only physical client interface. The already retired
old PCM HAL/daemon and audiomxd injection remain absent. Receiver/voice media
and remaining subsystem process-adapter migration are still incomplete.

The new HAL compiles for selected22G100 arm64e, signed with4096-byte pages.
The full source kernel builds, and fresh native closure generation reports
31components with0 unresolved imports. The selected original IOLogv binding
and Sheng unsupported FairPlay H2/adid service policy from387 remain. Host
build success is not a speaker, USB-session or microphone device result.

Deployment uses the current unmounted REC OS on demand and actual native
APFS write requests only. No system/Data backup, Data reset, automatic UI
interaction or USB-failure reboot is introduced. Genuine panic-to-REC stays.

Actual388: installed1679360 changed OS bytes, reading265MiB on demand;
Data/SystemOS were preserved. Fastboot returned Sending2.694s and
Booting10.130s. Passive observation lasted312.43seconds, with no recovery
observed and no host-requested reboot/UI action. Native AMDeviceConnect
returns0 and ProductType is iPhone16,2. A locked pair request returns
PasswordProtected; after the user's unlock/trust it returns PermissionError
and Validate reports MissingPairRecord. Audio/IORegistry services remain
inaccessible without a session. The user explicitly confirms speaker silence.
The native recovery request returns SessionInactive. Thus USB connection and
short startup improve, but speaker and paired USB services are not qualified.
The next REC read must distinguish HAL load/open, clock rejection and actual
DSP start/completion; do not infer the cause from plugin compilation alone.
