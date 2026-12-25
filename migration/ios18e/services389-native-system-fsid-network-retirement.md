# Native system identity and remaining network boundaries389

388 installs the standard Sheng-style HAL client and a kernel message-buffer
critical-section fix. The user confirms desktop but silent speaker. A full
312-second passive startup observation records no automatic recovery. Native
AMDeviceConnect now succeeds and reads the original ProductType iPhone16,2;
this crosses the earlier lockdown initialization timeout. Pairing remains
unqualified: the actual requests report PasswordProtected while locked,
then PermissionError after the user's unlock/trust. Validate reports a
missing pair record. The native recovery request returns SessionInactive.
No native-client patch or forged certificate/pair record is introduced.

The UniXNU USB guide requires /System and the system daemon's executable to
report the same filesystem number. Current11417's statfs64 path still
reports the separate SystemOS root-union number.389 adapts upstream
native-union-statfs-fsid.patch: only a union mounted over a root VROOT vnode
returns the underlying root filesystem number through statfs64. Other
mount identities, APFS volumes and device geometry remain unchanged. This
is the upstream OS filesystem contract, not a lockdown-specific hook.
Host/device qualification of the pairing result stays separate.

The obsolete userland/package-network.c DNS exporter has no remaining
source/build/runtime caller after Sileo/rootful retirement. It is deleted
from the source catalog.389's installed retirement list removes its exact
old executable/job if present. Native configd's DNS and real Wi-Fi links
remain authoritative. The current Wi-Fi bootstrap still configures real
SC services and has not yet been replaced by a native InterfaceNamer
completion path; deleting it before a functional replacement would break
previous networking and is not claimed as completed migration.

Baseband hardware/QMUX/PDP/IMS request ownership already runs in the kernel.
The existing native-process IMS/call/RFS compatibility remains explicitly
pending replacement through real protocol/service boundaries. An unused
custom state service or moving the same hook into another program would
not satisfy migration. Current source/ABI review uses the official Wi-Fi
and baseband layer definitions; SM8475/QCA6490/X65 hardware values and real
completion/SIM/network state remain unchanged.

The next installation requires REC because original native pairing/service
permissions currently prevent remote logging and restart. The user has been
asked to return REC while the kernel is built. No live APFS reads, system
backup, Data wipe or interactive phone automation is performed.

References:
- https://unixnu.com/zh/porting/usb
- https://unixnu.com/zh/porting/network
- https://unixnu.com/zh/porting/baseband
- UniXNU patches/xnu-12377/native-union-statfs-fsid.patch
