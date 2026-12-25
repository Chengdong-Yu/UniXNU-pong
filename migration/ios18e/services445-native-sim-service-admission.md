# Actual SIM service admission445

An existing GID file does not establish that the card permits its service.
The independent UIM group reader now observes the selected application's actual
service table before reading either group. For a USIM it uses availability
bits17/18 in EF_UST; for a SIM it requires allocation and activation for
services15/16 in EF_SST. Both use file6f38 on the actual selected application's
path. The interpretation follows
[ETSI TS31.102 sections4.2.8–11](https://www.etsi.org/deliver/etsi_ts/131100_131199/131102/18.06.02_60/ts_131102v180602p.pdf)
and [ETSI TS51.011 sections10.3.7 and11.5.7–8](https://www.etsi.org/deliver/etsi_ts/151000_151099/151011/04.07.00_60/ts_151011v040700p.pdf).
An unallocated SIM service's activation bit does not admit the operation.
An observed unavailable service returns ENOTSUP before any GID file request;
missing reviewed bits or an unreadable table remain errors, without inferring
that a carrier qualifier is absent.

The table operation uses the existing own QMI file codec: actual transparent
attributes, exact full read and a second extent observation. It bounds the table
to512bytes and rejects malformed metadata, records, unexpected files, encrypted
data, card status errors, transport changes and stale timestamps. The attributes
parser is shared privately with the existing GID codec; callers still address
only reviewed files, with no public arbitrary-file interface. Service security
attributes and card state are never changed.

After the GID read and its own extent confirmation, the reader observes the
service table again and requires the same application type and complete bytes.
This detects an observed service-allocation or activation change within an
otherwise unchanged card application. A newly submitted CardStatus command
still follows all file work. Each asynchronous step checks the current group
operation and actual card/application/channel lifetime. The complete result
expires45seconds after its oldest service-table or group observation. These
checks establish bounded observations; they do not promise atomic SIM contents
or prevent a later OTA change. Each actual wire request retains its existing
timeout, with no automatic retry or mutation.

The original identity-authorized native GID requests consume this flow directly.
No extra listener, protocol, native client modification or service-table state
publication is introduced. One operation per group kind and the shared16-total
identity/home/group waiter bound remain. Table and group values remain transient,
without logs or persistent storage. Existing ICCID/IMSI/home-network interfaces,
extents and grants remain unchanged.

Further original carrier investigation resolved distinct match proxy, bundle
factory, manager and per-slot policy producers. The native MobileHelper evidence
shows resource-update roles; no complete reusable carrier-matching endpoint has
been established. Full matching, configuration merge, signed overrides, SPN,
emergency APN, sender personalities and native six-field call capabilities remain
unfinished. No PLMN-only/default bundle or fabricated capability is selected.
Three old injection rules and eight source files with patch sites remain.

Source-only Python AST, JSON/TOML, recursive selection/retirement and whitespace
inspection run. Current source is uncompiled and unlinked, with no tests, signing,
image verification, device access, installation or boot. All798 deleted uninstalled
products remain absent. Build only after the complete source migration and full
obsolete-path audit; installation and boot still require later authorization.
