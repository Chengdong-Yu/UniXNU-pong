# IPA5.1 secure-owner correction and custom native charging sound

Pong/SM8475/X65, native iPhone17,2 iOS18.6.2 22G100 arm64e.

242's current device log mounts all three real UFS/APFS windows but stops
after IP0 ACK before PAS15/MPSS bring-up, USB and native launchd complete.
Review of this board's actual NothingOSS revision
`c402fcdb3a1523d10b15ef1123bced45456f7592` `ipa-v3.c`9435–9443
identifies the mistake: global GSI setup is performed by the normal-world
driver only on IPA3.0/emulation. IPA3.1+ hardware uses TrustZone, and the
signed MDT/PAS path does not use manual firmware-engine enable.

243 removes those inappropriate global register accesses, preserving
authenticated PAS15 loading, physical EE status observation, real IP0
clock ACK and foreign-owner checks. No rollback image or broad disable of
cellular support is used. The current UFS register31 fix, read-only ready
SIM/USIM ICCID/IMSI reader, native RFS applicability policy, shared-IPCC
owner/counters and bounded WDA format negotiation remain in place.

The user-supplied `arale_yume_wa_power_once.ogg` is1.4seconds/48kHz stereo.
Host `afconvert` decodes it to a real signed16-bit PCM CAF at the same rate
and channel layout. `userland/charging_sound18.py` stages it at the native
`System/Library/Audio/UISounds/connect_power.caf` path, retaining the actual
SystemSound player, existing volume and disabled-lock-sound preferences.
The previous resource is backed up locally. The original OGG and decoded
CAF remain local assets, not public repository inputs. No new player,
decoder service, volume boost or repeated playback timer is added.

Kernel compilation and exact native binding/closure are separate host
evidence. The freshly captured guest OS is updated by changed bands only;
SystemOS and128GB Data are preserved. No image hashes/benchmarks/readback,
PR/push, reboot timer or post-boot automatic reset. Mobile-data success
requires actual NAS registration plus IPA/GSI/PDP packet flow and is not
inferred from SIM identity or firmware authentication.
