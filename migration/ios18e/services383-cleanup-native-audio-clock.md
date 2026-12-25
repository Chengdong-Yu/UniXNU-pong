# Userland cleanup and native audio clock handoff383

The user confirmed382 USB/baseband behavior working and reported a silent
speaker. Mac native Mux connection62078 still returned0 while its QueryType
reader timed out. That narrower host observation does not override the
user's functional report; native session qualification remains explicit.
Recovery pstore was overwritten by a subsequent Linux boot, so it cannot
be cited as382 XNU audio evidence. Bounded Data reads show native media
volume0.5 and saved ringer preference nonzero; this does not prove hardware
PCM or speaker output.

## Retired code

baseband_paths18.cpp and its cellular_models18/cellular_path18 headers,
startup job, helper injection targets and one-shot network request policy
are removed. The matching static preboot firmware view remains functional.
The boot-handoff library and actual PAS-owner policy are staged by a
separate stage_boot_owner function, without a diagnostic job. Native
assertion/outbound observers and Sileo/rootful were already retired earlier.
SpringBoard's audio_volume18 firstboot volume/ringtone restoration is
removed, preserving stored user preferences and native IOAudio2 gain/mute.
Installed obsolete helper/job/cache entries are retired before boot.

## Audio kernel boundary

Previously the CoreAudio host-clock handshake depended on a thread injected
into audiomxd.383 derives the exact selected original22G100 CoreAudio
UUID/getter/literal from the restore input, observes the current source
kernel task's shared-region slide, checks the caller's actual mapped UUID
and getter, then uses the same real mach-timebase/physical-page handoff as
Sheng. The literal must be original24MHz or the actual expected value;
unknown code or values are refused. Native IOAudio2/PongAudio UserClient
opening owns the handoff before publication to that client. No process
function, method, clock-conversion interpose or userspace polling thread
implements this step. audio_clock18.h is deleted and the media library
rebuilt. Upstream-required codec/VideoToolbox implementation stays at its
native boundary; its separate process adaptation is still pending.
Output stop now takes the same global route-selection gate as start,
preventing a speaker/receiver start racing an old route's drain/retirement.
No PCM, DSP completion or audible output is inferred from compilation.

Full migration remains incomplete. Independent kernel VOICE/cellular state,
real WAN transport and remaining native framework/service boundaries stay
tracked in the migration matrix. No backup, Data reset, automatic UI test
or USB-failure reboot is introduced. Genuine panic recovery remains enabled.

The retired custom CDC command/native-info/port-discovery tools and the
superseded audio runtime builder are also deleted. The old22H374
Preferences-only adapter is not selected by the current native build and
is removed with its compile branch/call. Build-time source derivation,
installation and panic recovery inputs remain functional.
