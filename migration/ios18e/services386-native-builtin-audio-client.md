# Original built-in audio client386

Source review after385 identifies a missing native consumer: the old
board-only HAL projection still hides every Apple HAL bundle. Retiring
PongAudio.driver left the projection empty. Original22G100
BuiltinAudioPlugin depends on AudioServerDriverTransports_IOA2 and is the
native client boundary for the kernel IOAudio2 endpoints. A published
kernel endpoint does not replace this missing consumer.

386 stages the matching original BuiltinAudioPlugin.driver into the
selected HAL projection, preserving its code, resources, signature and
native dependencies. The build/install path checks the original bundle
identity, architecture, regular-file/root ownership and refuses aliases.
It does not restore the old Pong PCM HAL, wrap native methods, inject a
client or advertise unavailable Apple hardware. Other unsupported HALs
remain outside the projection until their transport exists, following
Sheng's interface boundary. Native Speaker/Receiver and actual DSP
completion ownership stay in the kernel. Audible output still needs the
user/device result; code inspection alone does not prove the root cause.

The385 selected Sheng development policy is retained. Actual lock/I/O
errors, assertions and panic recovery remain active. Source kernel and
31-component pairing remain unchanged from384; only the native client
projection/boot namespace changes. No system backup, Data wipe, automatic
UI check or USB-failure restart is introduced. Remaining hardware migration
and functional process-adapter retirement stay incomplete.

The duplicate SpringBoard VoLTE-enable constructor is deleted from source
and UI linkage. Actual kernel IMS settings/IMSA state machines already own
the physical request, ACK and readback. Its unused request marker is retired;
saved preferences are preserved. Other native call-model adapters remain
explicitly pending replacement through native interfaces.
