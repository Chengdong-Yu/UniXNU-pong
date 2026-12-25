# Native stored framebuffer, physical SIM availability and handset microphones

The user first requested a trial without the SIM, then reinserted it and explicitly reauthorized calling10001. The342 functional order is physical audio status, authorized10001 only, then CloudGame. No SMS recipient is authorized. Display, brightness, app exit and real microphone completion are separate qualifications. Automatic reboot timers remain off.

## Rotated framebuffer

341 logs an unplanar BGRA surface with physical1080x2412,4352byte rows and10498048bytes, requested as logical2412x1080. Native app/scene state advances to landscape while physical scanout retains the prior call frame; the CloudGame main-thread sample is idle. The existing plain-surface row-pitch refusal is real and is not suppressed.

An explicit runtime integration API now accepts an actual stored-frame extent for a framebuffer-only, render-target-only quarter-turn. The supplied physical extent must exactly equal the existing rotation transform's stored extent. The existing physical row alignment, format, buffer/allocation reach and real GPU ownership checks remain. The ordinary Metal surface API keeps its existing rules. The frontend calls the extension only for matching actual IOSurface dimensions and a native nonzero rotation/framebuffer flag, and records whether it ran. Neither pitch nor allocation length is fabricated. Cache runtime version changes from50520329 to50520342.

## Card removal

The native IMS adapter additionally consumes the real primary UIM CardState. An absent/error card or real link loss withdraws cached native IMS/call availability even if an older IMSA response remains present. Unknown or malformed slot data stays unknown. The physical modem's registry identity/IMSA results are not overwritten, and no card or registration is manufactured.

## Factory handset capture

Nothing's actual vendor-cape handset-mic route enables AMIC1/ADC1 and AMIC5/ADC4, gain6. Pong's DT sets micbias1/4 to2750mV and slave port0/lane1 plus port1/lane2. The source now includes the missing ADC4 INP5 request/mode/clock sequence, slave channel2, masterDP3/channel2 and TXdec3/SWR_MIC9 alongside the existing primary path. Two ADC_LP channels select the original9.6MHz aggregate clock encoding. CodecDMA TX3 uses channels2/3 (mask12). All writes are volatile route controls; no OTP/MTP or calibration is written.

AudioReach requests actual48k S16 stereo. Matched completed DMA frames are downmixed using a32-bit sum into the original mono input ring. Tokens, handle, source, addresses, offsets, frame alignment, real nonzero samples and graph-stop retirement remain mandatory. Speaker playback and receiver profile ownership remain independent. No microphone or receiver success is inferred from configuration acknowledgement.

## Build

Native kernel compilation returned0. Fresh native map/closure resolves27components with0unresolved targets. Rust release/fatLTO completed in13m29s. The linked image received the mandatory upstream PAC rewrite (13087BLR/2182BR), then signing and a matching plugin. Device results are pending.

References: UniXNU baseband, GPU diagnostics and power porting guides; NothingOSS SM8475 c402fcdb3a1523d10b15ef1123bced45456f7592 vendor-cape mixer, WCD938x/SoundWire/LPASS sources and the actual Pong device tree. Electrical values remain Pong-specific.

##343 device result and344 update

342 panicked on the genuine missing-root deadline; no new userland ran.
The343 retry using the same kernel crossed root publication and exposed
the current audio/display evidence. The physical dual-mic route configured,
but the downmixed PCM remains zero and input remains unqualified.
The panel readback was3147/4095 with no brightness error.
The authorized10001 call still reaches native VoNR then is rejected by
libIPTelephony's uninitialized AP stack before a modem Dial.

The new stored-frame path was called with real rotation3, framebufferOnly1
and usage5 (render target plus shader read), and rejected the latter.344
accepts that measured readonly usage and names the validated physical rows
for backing accesses, preserving normal Metal behavior for every other API.
Runtime cache version is50520344. New build/device outcomes are pending.
