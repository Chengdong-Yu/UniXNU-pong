# Native modem capabilities458

The independent service now owns a device-global DMS capability reader through
its existing genuine IOABP/QMUX broker. The controller's startup waits for the
actual capability query in addition to NAS, IMS and VOICE; stop, destruction
and explicit reopen also close this component. No process injection or native
Mach-port handoff is added, and the controller remains unactivated.

The wire input is DMS service2 GetCapabilities20, whose Info TLV contains two
32-bit channel rates, data-service and SIM capability bytes, and a byte-counted
radio-interface list. The own bounded decoder follows the public
[libqmi DMS schema](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/data/qmi-service-dms.json).
The DMS radio namespace is distinct from NAS: its NR code is10. Its data/SIM
bytes describe device capability; they are not card presence, attachment or
call readiness. These enum meanings are recorded by the primary
[DMS enum definitions](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/src/libqmi-glib/qmi-enums-dms.h).
No library implementation is copied or linked.

The decoder checks the successful operation result, message/service/reply shape,
nonzero actual channel/client/transaction/receipt and freshness. It rejects
duplicate/truncated TLVs, wrong Info extents, duplicate radios and more than32
reported radio entries. Real channel rates, wire order, empty lists and unknown
future enum bytes remain actual observations. Missing/malformed/failed input
returns an error; no board model, presented Apple identity or assumed chipset
capability fills a missing value. Actual QMI error codes remain errors.

The session allocates an actual owned DMS client and sends the read-only query.
It checks the returned allocation and channel generation and preserves the
broker's transaction and ownership checks. The device-global service has no
invented subscription binding or UIM dependency. Requests use a five-second
transport timeout and at most one capability query is in flight. Start/refresh
waiters coalesce onto that query; snapshot reads return only current observed
state. No indication-registration ACK or current operating mode is fabricated.

At most16 callbacks are admitted atomically before queue submission. Fixed
waiter storage and a coalesced stop submission bound queued service work. The
counter remains held until the actual invocation is released. Stop withdraws
facts, completes pending callers with the real reason, releases only its owned
client and revokes delayed callbacks by session/allocation/channel identity.
Channel failure also withdraws state. Generation and observation counters cannot
wrap into a reused lifetime. The existing broker retains quarantined failed
releases until real channel close.

Capabilities expire45seconds after actual transport receipt; a local timer only
withdraws expired facts. It does not renew them, query periodically, restart the
modem or retry a failed mutation. Explicit refresh returns a newly observed
reply. A read failure removes old capabilities and retains its error. The
component has no SetOperatingMode, SIM, provisioning, firmware-update or reset
operation. Hardware capability is not provisioned service, NAS registration,
native requested technology, emergency policy, IMS/call or media availability.

Native ABI investigation also continued after restoring the existing development
volume and original OS/SystemOS input mounts. The two ABI images were mounted
read-only through the user's requested macOS administrator dialog, without image
verification. Original CommCenter uses a separate WirelessTechnologyList in its
multimode layer. Its AllowedMultimodeSIMs input has an ordinary-SIM branch and
a separate1x/GW branch, and the higher-level caller can undo a generated overlay
according to the supplied technology list. This source does not map DMS raw
radios directly to that native list or claim the full multimode policy complete.

The future component recipe includes NativeDmsSession but has not run. Its
metadata also now describes the current shared carrier scorer and base/device/
MVNO pipeline after the obsolete async alias reader was retired. No native
wire, endpoint, job, notification, value log, persistent cache, filesystem/SIM
mutation or original-process modification is introduced. Full native carrier
layer order/trust/lifecycle/consumers, calling/SMS/data/media, coherent ownership,
hardware and obsolete-path retirement remain required.

All current migration source remains uncompiled and unlinked. Only bounded
source/ABI, Python AST, JSON/TOML, selection/retirement and whitespace inspection
run. No target function, signature verification, hash, test, compiler, linker,
signing, phone access, installation or boot is executed. Component count is now24;
three old injection rules and eight patch-site files remain. All798 previously
deleted uninstalled build files stay absent, with no current candidate. Finish
all migration source and full obsolete-path audit before building. Installation
and boot remain held until the user's later explicit instruction.
