# Playback route, independent physical key recovery and USB trust393

The user requests prioritizing USB, speaker/volume and intermittent Power,
completing the concrete source repairs before another temporary boot. The
full native hardware migration remains active, with further Wi-Fi/baseband
work behind these regressions. No new device trial is claimed here.

Actual392 has a312-second passive startup observation without panic/recovery.
Later raw logs show SpringBoard-requested shutdown and native Mux88reads/
64writes with0errors,0short packets and0duplicates. It does not repeat391's
IRQ-drain panic. Standard HAL factory/initialize remain successful, without
siso/drte rejection, but playback StartIO is absent. The user confirms silent
speaker and intermittent Power. These facts require separating native route
selection, physical PCM ownership and host pairing completion.

Speaker/volume: a standard HAL device being discovered/open does not connect
its port to the embedded native media route.393's normal HAL consumer now
looks up its actual physical UID and the real VirtualAudio default device
and plugin, enumerates connected ptbo ports and selects only its own UID.
It calls the existing native connected-port and route-configuration APIs;
original native result/reason remains authoritative. The selected22G100
MediaExperience UUID, entry instructions, four-argument route ABI, output
reason and actual port/configuration strings are read from the supplied
restore. The local API is resolved only inside the unchanged audio server's
already loaded matching image. No native instruction, method, symbol import,
callback, certificate or device model is overwritten. This is a normal native
route consumer at the user-prioritized Sheng HAL boundary, not restoration of
the retired injected clock/PCM/route helper. The kernel still owns native
volume/mute, host clock, ring conversion, physical route, AudioReach and TFA
DMA completion. Only a genuinely accepted native route may be reported.
The worker runs outside driver callbacks/locks, is bounded, and does not
play synthetic samples or launch an app. Actual audible output stays a device
qualification; microphone and voice media are still unqualified.

Power: the old observer permanently exits after8read failures, leaving every
button unavailable until reboot. Worse, failed GPIO6/VolumeUp observation
invalidates valid PON Power/Resin too.393 gives PON and GPIO independent
failure counters and validity, retains bounded physical reads after a loss,
and cancels only the affected held reports. A real observed release is
required before its next accepted press, preventing a stale held Power event
or synthetic new press. Valid PON events continue when GPIO6 fails. If all
observations fail, the thread backs off20ms; if a peripheral remains valid,
the existing2ms fallback continues. IRQ-primary8ms recheck and the native
GIC owner-clearing/masking contract remain. No user-space HID fallback exists.

USB: the real native server logs user's trust acceptance, while the earlier
host pairing process exits on PairingDialogResponsePending and closes that
connection. The private standard host pairing client now keeps the same
connection, host keys and request alive while native trust completes. It
persists only genuine device-accepted records and uses verified paired TLS;
optional protected Wi-Fi metadata is queried after session setup. There is no
guest lockdownd patch, generated Apple attestation or forced success. Private
host credentials and task helpers remain outside public source. Native
pairing/service transfer still requires actual device evidence.

Old PowerUI/battery method replacements, custom audio UserClient/PCM HAL and
old USB Mux implementation remain retired before this trial. Wi-Fi remains
kernel/native Apple80211 with real naming support, but its configuration
helper is explicitly not yet retired/qualified. No system/Data backup, Data
reset, automatic UI/dial actions or USB-failure restart is used. Genuine
panic-to-REC and explicit native restart remain.

Host build/install: final independent-peripheral kernel build returns0,
standard arm64e HAL compiles, and fresh native closure is31components with
0unresolved imports. The first assembled candidate was superseded before
any device boot when GPIO/PON shared-failure handling was found; its generated
packing is retired. The final image is boot-fixed, using the final source
kernel, fresh bindings, selected300loader and matching firmware namespace.
The on-demand update commits1921024 OS bytes, reading265MiB; Data and
SystemOS are preserved and no full backup/readback is performed. Temporary
Fastboot reports Sending2.700s and Booting5.136s, and original USB enumerates.
Pairing, audible output and Power still require the actual device result.

Actual393: the user reports continued silent speaker/possible key issue.
Passive startup observation lasts310.33seconds without automatic recovery.
The private native USB client completes genuine Pair and StartSession,
authenticates the native TLS peer against the actual device pairing public
key, and saves the accepted host record. It identifies a concrete descriptor
mismatch: USB serial is36characters, original lockdownd UniqueDeviceID is40;
using the original paired identity allows native usbmux record save. Original
MobileDevice still uses its cached descriptor identity, so full Finder/client
compatibility is not claimed. No Apple attestation or DRM certificate is made.

Actual native diagnostics_relay startup and IORegistry requests return Success
for PongAudio, IOAudio2Device and IO80211Interface. AFC startup and its actual
root-directory read succeed. The Speaker volume control is13, mute0. The
microphone remains capture-stage6 without completed PCM. No audio success is
inferred from a paired USB session. The genuine diagnostics Restart request
returns Success; the subsequent recovery transition is observed separately.
