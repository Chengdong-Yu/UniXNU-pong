# Native raw-IP PDP registration and paired AFC file access

Target: native22G100 arm64e on actual Pong/SM8475, preserving full upstream
main sync from247 and board-specific IPA5.1/GSI3.0 ownership.

## Actual248 result

Fastboot Sending2.709s/Booting10.130s succeeded. Four bounded USB captures
and a real Mac native pairing/session/diagnostics exchange completed.
The physical USIM reaches READY and actual ICCID/IMSI/MSISDN remain
available. Native CoreTelephony still reports NotReady. DMS stays OFFLINE3.
The command fence still has zero events and times out; resource budgets
and byte doorbell alone are therefore not claimed as a complete fix.

## iOS network-device registration

Adapt the upstream QcomBaseband raw-IP interface implementation, retaining
its authorship and license. Register four actual cellular ifnets pdp_ip0
through3, PF_INET/PF_INET6 plumbers, raw-IP demux, BPF attachment, bounded
output queues and actual counters. Start down and gate each address family
on both matched WDS lifecycle and the physical WAN backend's ready().
Disconnect/release revokes client state; an IPv4 disconnect does not clear
an independently active IPv6 client. Never set an IP address, route, DNS,
IFF_RUNNING or packet-success counter from UI intent or a timer.

Publish native AppleBasebandPCIPDPManagerBase/Manager/MAVPDPManager class
hierarchy and AppleIPAppender backed by this real control/ifnet layer.
Appender traffic blocking actually gates the bounded queues. Apple QoS
prepend/metadata trailers can be disabled; enabling an absent feature
returns unsupported. Other unsupported calls retain their errors instead
of upstream's blanket zero-success replies. This publication is software
device presence, not evidence of physical WAN initialization or traffic.
The physical owner must install its actual send/ready/receive hooks.

Record actual failure RP, WP, fetch pointers, QoS, GSI error/global state
and SMMU FSR/FAR when a real command times out. Repeat only the captured
values in bounded snapshots so early USB enumeration cannot lose the
specific fault evidence; no later reads of unpowered hardware are needed.

## Native USB AFC

Host AFC service launch and TCP connection work, but actual native afcd
exits1 within about30ms on every request. Its original22G100 program issues
`com.apple.afc.root`, whereas the current real Pong file-lease provider
supports read/read-write classes. A scoped afcd-only adapter maps that
class to a real kernel read-write lease only for the actual mobile-owned
Media or CrashReporter root. Preserve native profile errors, file-lease
authorization, pairing/TLS, AFC framing and the original mobile daemon.
No root AFC service, fake token or generic sandbox-success override.

The requested original MP3 remains a private input. Retry its direct USB
AFC upload after the native daemon survives initialization. The Data copy
helper also uses the mounted22G100 SystemVersion.plist rather than an
early, not-yet-published kern.osversion gate, and logs actual copy results.
Both mechanisms target only the explicitly requested named file at
`/private/var/mobile/Media/Music`.

Host compilation, native device publication, actual Data copy, real modem
registration and mobile packet traffic are separate outcomes. Keep
Data128/SystemOS, USB pairing, WiFi, brightness, input, Glyph, native audio,
requested ringtone and lock-audio preferences. Incremental OS writes only;
no timer/automatic return to REC, PR/push, benchmark or image audit.

## Actual249 outcomes

The native source kernel compiled,27-component closure has zero unresolved
targets and48MiB changed OS bands were installed. Fastboot Sending2.702s/
Booting10.177s OKAY. Four bounded USB captures completed. Actual pstore
confirms all four pdp_ip ifnets registered with result0, native manager1
and appender1. Their actual families/traffic remain0; link is not invented.

Native paired USB AFC service/connection and directory operations now
succeed. The original MP3 upload returned0, wrote4471296bytes and closed
successfully. A bounded read of the unmounted Data directory metadata
confirms the named file and that size. Native afcd logs confirm a real
caller-owned directory lease1. No audio contents, image digest or image
readback comparison was used. The unused boot-copy helper's path guard
returned8; the actual file came from the successful requested USB upload.

Mobile data is still not working. Actual GSI command RP and WP both reach
0x20000010, but event producer stays0x20010000 and no completion is returned.
Global GSI error status is0. FSR0x400 lies outside the driver's valid
fault mask0xc00001fe, so the stale FAR is not grounds for widening DMA
mappings. Services250 follows the actual DT's event-pointer DDR-update
policy and the original command event moderation setup.
