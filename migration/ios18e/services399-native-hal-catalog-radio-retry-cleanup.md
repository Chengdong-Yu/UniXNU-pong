#399 native HAL catalog, radio recovery and unused-source cleanup

## Device evidence before399

397 and398 pass native root startup, ordinary USB pairing/session and syslog.
Requested native recovery succeeds. The user confirms398 still has no speaker
or usable cellular service. Physical MPSS/PAS/SMP2P/QRTR and real SIM READY,
ICCID/IMSI reads persist, but DMS reports mode5 and IMS remains unregistered.
Native ABM statistics have a ready timestamp and empty boot-failure reason;
this is not the older missing-firmware-path failure. Registration and WAN
success are not inferred from these transport/boot results.

398 removes the two-bundle System HAL bind mount and its installed projection.
The original native catalog becomes visible. The board bundle installed there
has not yielded a native StartIO or audible result. Actual selected22G100
CoreAudio contains Library/Audio/Plug-Ins/HAL, System/Library/Audio/Plug-Ins/HAL
and Library/Apple/Audio/Plug-Ins/HAL paths. MediaExperience explicitly refers
to Library/Audio/Plug-Ins/HAL/VirtualAudio.plugin. Bounded actual OS native
reads confirm that original plugin and its real factory/type metadata exist;
it must not be synthesized or replaced.399 installs the standard Pong HAL
beside it, keeps both original catalogs intact and removes only the prior
owned board bundle from System. No duplicate projection, native image patch,
method replacement or fabricated route result is introduced. The standard
HAL/native driver boundary remains the Sheng implementation choice.

## Kernel radio recovery

The previous DMS status owner immediately canceled an ONLINE operation on
DeviceNotReady52, despite having a three-attempt timeout budget.399 retains
the actual error but retries that transient response after1s within the same
three-attempt budget, only while the latest native DMS intent is ONLINE.
A newly observed real RF initialization-ready edge re-evaluates an existing
native ONLINE request when SIM is actually ready. Unchanged polling cannot
reset the attempt budget. Subsequent native non-ONLINE intent cancels further
sends, retaining ownership of any already issued response. No LOW_POWER/reset
cycling, NV write, invented registration, flight-mode override or fake ACK.
The native requested mode is exposed as PongNativeRadioIntent, explicitly an
intent rather than a physical radio state. Its actual399 value and modem
response must be qualified on the device.

## Cleanup

Delete four unreferenced files after reviewing build/include/recipe/bootstrap
references: phone-register.m, phone_components18.py (old iPad ARM64/XR Phone
import/registration), runtime_state18.h and runtime-state-entitlements.plist
(unused process stack diagnostics). Keep the active native app registration
source and functional build/install/recovery inputs. Remove the unused
synthetic component/USB identity-file generator and its updater maintenance;
there is no runtime reader. Retire only its root-owned pong configuration.
Actual private board identity now belongs to the kernel DT input and is not
removed, regenerated or published. The remaining functional client adapters
are still tracked as migration debt and are not declared replaced or deleted.

Kernel/HAL/runtime host results and actual399 device results are recorded
separately after completion. No system/Data backup, Data reset, UI automation,
dial/SMS or success fabrication is used. Final successful trial stays running.


## Actual399 trial

Final source kernel and fresh31-component closure/0 unresolved imports and
matching native boot image complete. The first host-only stage stopped
before any device write because cleanup removed the optional rfs default;
rfs=None is restored. Tracking remained398/pendingnull. A fresh current-OS
update then commits1,695,744 bytes with275MiB of reads; final receipt is
services399/os-native-update-final/installation.json. Old uncommitted shadow
and changed-block artifacts are retired, retaining failure evidence.

The final native audio policy places PongNativeAudio.driver in the actual
Library HAL directory and retires only its owned former System copy. The
removed overlay remains absent and original native VirtualAudio is preserved.
Temporary boot completes Sending2.695s/Booting10.189s. Ordinary pairing/TLS
syslog and all three diagnostics readers succeed; no UI actions or host
reboot follow. The phone remains running.

Actual native radio intent is0; modem repeatedly returns ONLINE0. NAS reports
Registration1 (registered), PSAttach1 (attached), CSAttach2 and RadioMask256
(LTE). IMS registration2, voice2, SMS2 and configuration acknowledged1 are
physical results. These restore current radio/registration evidence, but do
not establish an addressed WDS session, internet transfer or call audio.
No status-owner DeviceNotReady retry is logged in this capture; do not assert
that a particular retry caused this successful registration.

The standard HAL does load, but its native connected-port query still returns
UnknownProperty/who? (0x77686f3f); VirtualAudio reports not initialized. Speaker
is NOT qualified restored. Existing selected-native API disassembly is under
private services400 inputs for the next repair; no unqualified native calls
or client patches have been added. Mic/receiver/voice media and the remaining
hardware migration stay open. The full goal is active, not complete.

Focused host-only logging receives101,683,208 bytes and stores1,083,690,
retaining first repeated Bluetooth failures and suppressing492,469 repeats.
Native guest logging and error returns are unchanged; no diagnostic injection
is installed or published.
