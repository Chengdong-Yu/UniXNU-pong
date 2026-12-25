# Persistent native island and Pong microphone/receiver prerequisites

Active goal: actual VoLTE registration, persistent idle Dynamic Island,
and microphone/receiver integration using the UniXNU DSP/audio guide.
The user is removing the SIM. Actual IMS carrier authentication cannot
complete without the SIM; retain unknown/unregistered state, never inject
subscriber credentials or false registration. Continue remaining hardware
and native system integration while the physical card is absent.

## Persistent island

Services293 qualified a native system-aperture controller, active scene
and original125.3x36.7-point region, but no idle visual backing on Pong's
uncut display. User now explicitly requests a constantly present island.
Add a noninteractive black capsule at the actual native region, inside
the original SBSystemApertureWindow. Native controller, activity rendering,
window/orientation/power lifecycle and touch delivery remain unchanged.
Never create a fake activity, call/timer state, wake event or always-on
screen assertion. Layout follows the original window with no periodic
render timer; cache the validated root policy instead of opening files
on every layout. Native activities render above the backing.

## Audio evidence and actual board routes

Read https://unixnu.com/zh/porting/power and the linked Sheng AudioProbe,
AudioReach and HAL sources, then actual Pong DTS/NothingOSS audio-kernel
at c402fcdb3a1523d10b15ef1123bced45456f7592. Read only the active vendor
mixer XML through a temporary read-only vendor_b mount; unmount before
leaving REC. No firmware/NV or full system copy was performed.

Actual mixer_paths_waipio_qrd: handset uses TFA_CHIP_SELECTOR1 and the
factory receiver profile. Both TFA9873 devices have real receiver profiles
in this phone's CNT. Extend the existing private-profile extraction to
include those exact register fields; never invent analog gain/calibration.
Native handset microphone uses AMIC1/ADC1 and AMIC5/ADC4, TXdecimators2/3,
SWRM_TX2_CH1 and SWRM_TX3_CH2, handset ADC volume6. It is not Sheng's
AMIC3/ADC2 route. Record actual hardware in configs/pong-audio-codec-sm8475.json.

Pong WCD938x resetGPIO43, 1.8V supplyPM8350S10B/smpb10, TXmacro03220000,
VAmacro033f0000, TXSoundWire033b0000, LPI03440000/slew034da000. Actual
TXcodec ID000d01170223; RXcodec ID000d01170224. Implement independent
codec power/PRM/clock/SoundWire identification prerequisites, with bounded
real protocol replies and no dependent MMIO before clock ACK. Match the
physical codec ID before analog configuration. Keep the existing separate
tertiary-MI2S stereo speaker working if optional codec prerequisites fail.
Do not publish an input or report captured PCM before the real capture
graph, DMA reads and native input stream are implemented and observed.

Host kernel and native visual library compilation/deployment results are
recorded after completion. Receiver profile extraction does not by itself
qualify an active receiver route or OS input. Full goal remains active.
No system backup, Data reset, synthetic audio/network, PR/push or reboot timer.

## Host result and install preparation

Final kernel compilation succeeded after adding the native errno include.
Fresh native PAC closure has27 components and0 unresolved targets. The
persistent visual library and static init compiled and were4KiB signed;
source preparation includes the visual library as an optional component.
Actual REC device is on ADB5037 this time (5038 server did not own it), so
all current on-demand update commands use that observed port. The temporary
vendor read-only mount was explicitly unmounted. No full-system backup,
image comparison or filesystem overlay from an old guest checkpoint.
