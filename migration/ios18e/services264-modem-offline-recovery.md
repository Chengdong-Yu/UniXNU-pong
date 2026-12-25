# Actual modem OFFLINE recovery and network registration

263 restores NAS physical response progress, but DMS remains OFFLINE3 and
returns DeviceNotReady52 on ONLINE even after realSIMREADY/NAS recovery.
Add one bounded transient OFFLINE→LOW_POWER→ONLINE recovery, authorized
only by still-current native ONLINE intent and realSIMREADY. Never request
persistent-low-power, modem-reset or NV changes. Wait for actual LOW_POWER
readback before requestingONLINE; failed/timed-out readback does not
become success. Later native flight/offline intent cancels unsent recovery.

Record actual requested mode, DMS response/error, known extended-error
TLVe0/u32 and extra-field tags/lengths only. No subscriber or arbitraryTLV
contents. Normal diagnostic ONLINE remains an explicit physical command.
Preserve263boundedNASmultiplexing, actualSIM and IPA/WDS/IP packet gates.
Kernel compiled with final source; fresh native map/closure and current
namespace update follow, without a system backup or automatic reboot timer.
Device results remain pending.

## Actual264 result

Native closure27/0; changedOS331776bytes after245MiB on-demand reads, no
backup. Fastboot Sending2.696s/Booting10.175s OKAY; four45second USB
captures completed. NAS broker48accepted/48actualreplies/0pending, primary
binds0 and realemptysecondary95; SIMREADY7/primaryGW1. AfterREADY, direct
ONLINE0 returns52 with an additional physicalTLV10/4bytes. Bounded
LOW_POWER1 returns InvalidTransition60; no lowpowerreadback or subsequent
ONLINE recovery was fabricated. Radio remainsOFFLINE3/NASnotregistered;
actualWANpackets0. Need interpret the device's extra failure field and
actualmodemconfiguration independently of AppleIPCC.
