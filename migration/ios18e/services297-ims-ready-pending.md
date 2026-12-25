# Preserve early IMS DCM requests until actual SIM/PS readiness

Services296 successfully enumerates actual Pong WCD938x, device1,
hardware ID000d01170223, SoundWire master version01070000, stage11/error0.
No native microphone input or receiver call route is yet qualified. The
persistent native backing reports2 windows visible2, and the real native
system-aperture controller/scene retain actual geometry.

Actual IMS SetServicesEnabled0x8f ACKs, primary IMS/IMSA binds succeed,
but carrier registration remains0. The modem's startup DCM PDP request
arrives before UIM application readiness.296 rejected that real request
with37; later physical SIM READY, ONLINE0/NASregistered1/PSattached1 do
not cause that already-rejected startup request to resume. This concrete
timing failure prevents the newly implemented dedicated WDS dial path.

297 retains the actual validated APN/family/profile/sequence/instance and
peer transaction in a bounded pending session, waits at most90s for actual
SIM/ONLINE/PS readiness, then runs the real dedicated WDS sequence. It
never ACKs an unready or nonexistent PDP. Timeouts/removal retain actual
failure, and address notification still requires a real nonzero WDS
handle and assigned address. Original native Internet context is separate.
No subscriber content, fake registration, NV profile change, backup, Data
reset, benchmark, PR/push or automatic reboot timer. Full goal stays active.

Host297 full kernel compiled successfully with the final request-retention
source. Matching fresh PAC closure27/0 and boot were generated. Only the
candidate namespace is updated on demand, preserving installed persistent
island and latest brightness/volume adapters. Ordinary/panic reboot timers
remain disabled. Device result follows after temporary boot.

## Actual device: physical IMS registration achieved

The native update committed335872 OS bytes after221MiB of on-demand reads,
without backup/Data modification. The297 image booted successfully and
three actual USB captures completed.

Physical modem IMS registration is2 (fully registered), technology1 WWAN;
voice-service2 and SMS-service2 are available, voice technology1 WWAN.
The dedicated actual IMS PDP is1 and DCM last_error0. The explicit real
IMS/VoLTE enable request ACKed; no IMS request failures. This qualifies
actual carrier IMS registration and removes the startup37 blocker. It is
not proof of a working native iOS call, RTP/speech path or microphone.

The exact native iOS CTIMSRegistrationStatus still says voice0/SMS0, while
the physical modem's matched independent query/indication chain says
registered/available.298 adds a narrowly scoped actual-primary model
bridge using those real provider fields, preserving native query errors,
other slots and unknown states. It never derives success from a preference
or a software ACK. Full goal remains active for native integration,
actual mic PCM/input and receiver route qualification.
