#402 codec injection retirement and native Iris2 work

## Explicit hardware-decoding direction

The user rejects software decoding and requests the Sheng hardware route.
Delete the complete audio/video decoder-selection injection, including
four source/header files and scripts/build-pong-audio-codecs.py. Remove its
bootstrap rule and packaging entry; the same current-OS update retires the
installed root-owned library before boot. Also remove the remaining injected
MG AudioPlaybackCapability override and music/tone/timer consumers from the
identity adapter. Native playback capability must follow actual native audio
integration. No replacement software selection, interpose, native entry patch
or hardware-success claim is introduced. Original Apple components are not
removed or modified; real native codec errors remain authoritative.

The standard Pong audio HAL lives in drivers/PongPower at the Sheng-required
plugin boundary and remains. Speaker is still unavailable:401 user confirms
no output device. Standard kernel IOAudio2 publication alone does not establish
VirtualAudio/HAL device integration or audible PCM. The remaining general
process adapters now have eleven conditional selections and remain unfinished
migration; the independent cellular exception is not an injection exception.

## Concrete native video foundation

Read actual Pong DT /soc/qcom,vidc@aa00000 and Nothing's fixed waipio/Iris2
sources. Board inputs are MMIO aa00000/f0000, SPI174/GIC206, PAS9, vpu20_4v,
reserved9fd00000/700000, nonsecure SID2180/mask400 and pixel SID2187/mask400
with separate actual IOVA apertures. Secure contexts are not enabled.
The same native firmware packet header/packet layout and LX architecture
match Sheng's QcomIris HFI queue/writer API. Reuse its pinned IrisHfi.c directly
with Linux definitions from the same public source-lock revision. Pong's
board system-init packet uses independently confirmed waipio UBWC values
8/32/16/0/1/1/1. Packet capacity is validated before sequence ownership changes.

scripts/build-pong-video18e.py compiles the original HFI implementation and
Pong platform packet/range code using the selected real arm64e/native4K XNU
C recipe. libPongVideoProtocol.a builds. This is protocol code only, not yet
linked to a powered runtime owner. No decoder/provider is falsely published,
no frame is fabricated and no hardware MMIO/PAS call occurs in this stage.
The checked physical video profile is configs/pong-video-sm8475.json.

Actual active vendor_b is mounted erofs read-only to read only the original
signed vpu20_4v.mbn (2,024,040 bytes). The unsigned variant is not used.
The file stays private, with provenance, bounded ELF32 segment inspection
and no whole-partition backup or image hashing. Both temporary modem and
vendor read-only mounts are unmounted before update/boot. No firmware auth
or frame decode success is inferred from acquiring that input.

Remaining required runtime work is actual VideoCC/GDSC/RPMh, explicit carveout
ownership before relocation, SMMU/DMA queues, PAS9 auth, HFI INIT response,
real frame/buffer completion and selected22G100 native VideoToolbox transport.
Sheng's SM8550 addresses, VPU firmware and native27 ABI are not substituted.

## Startup and host evidence

401 reaches the desktop (user-confirmed) and ordinary paired native USB;
AFC starts and reads its directory after its injection library was retired.
Speaker remains silent.402 static bootstrap/remaining identity adapter and
native video protocol compile. It reuses401 kernel/map/image/ADT namespace;
matching current-OS update and actual runtime result are recorded separately.
No system or Data backup/reset, UI automation, automatic dial or SMS.
