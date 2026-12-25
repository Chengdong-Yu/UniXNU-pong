# Genuine native mobile MMS helper client474

The independent service now has an own client for the selected original
CommCenterMobileHelper's MMS preference read. The original helper runs as
mobile, separately from CommCenter's _wireless account. This genuine native
service boundary supplies the correct user context; the own source does not
read mobile preferences as _wireless or switch credentials.

The selected original TelephonyXPC client/server and helper were inspected
for the complete command boundary. The system Mach service is
com.apple.commcenter.mobile-helper-xpc. The native client uses privileged
system lookup with flags2 and sends checkIn with its own clientName. Command
inputs are flat dictionaries containing command, clientName, AppID and Key.
The signed32 native command status is in commandResult; handler output is
inside the separate commandData dictionary. PreferencesCopyValue names the
actual helper value within that data. An early source draft that treated the
payload as top-level was corrected after inspecting the exact native reply
parser and asynchronous server builder, before any build or execution.

The own API accepts only two explicit reviewed keys, MMS and MMS2, in
com.apple.mms_override. It never exposes an arbitrary preference, domain,
command or native-peer-supplied key. Those key choices remain explicit policy
inputs, separate from QMI physical-slot numbers. The clientName identifies
the own service; it is not an authorization credential. Real Mach/native
server admission remains authoritative, including actual remote errors.
No original handler, entitlement check or image is modified.

The original helper synchronizes its own native preference domain, reads
CurrentUser/AnyHost and serializes the actual property list to XPC data.
The own client sends only the reviewed read command and never a SetValue
command. Successful XPC_NULL is recorded separately from an immutable
dictionary, including a genuinely empty dictionary. Missing/malformed reply
fields remain errors. The original signed command error has its own NSError
domain and is never reinterpreted as errno or QMI status. Native CF property-
list parse errors are retained. No fabricated false preference or hardware/
service readiness result is returned.

There are at most16 process-wide admitted reads, counted before submission
to the own serial queue. A real pending callback keeps its admission lease
even after timeout or stop completes the caller. Check-in also retains an
actual read lease until its native callback finishes, so repeated timed-out
instances cannot create unlimited unresolved callbacks. The total deadline
is five seconds, including check-in and parsing. Timeout/connection failure
withdraws that instance and its pending work; it never reconnects or retries
automatically. Stop is immediate for admission and idempotent for cleanup.

Reply property lists are limited to1MiB serialized input,32 levels,16384
nodes and4MiB accounted scalar data, with bounded containers. Actual local
receipt time is captured before parsing and never renewed. Construction
creates no IPC connection; queries are explicit. There is no native server
port, launch job, package selection, subscriber-value log or persistent cache.

This component is still unactivated source. Integration with actual private
carrier/default-GSMA input and native APN/MMS policy remains necessary; this
file alone does not replace the combined cellular adapter or complete the
migration. Full carrier/personality/emergency/capability consumers, calling/
SMS/data/ownership and remaining hardware/media retirement remain unfinished.

Only source/ABI, Python AST, JSON/TOML, manifest/selection/retirement and
whitespace inspection run. Current source remains uncompiled/unlinked and
no helper query, check-in or target function is executed. Component count
is now25; three old injection rules/eight patch-site files remain. All798
deleted uninstalled products stay absent, with no current candidate. No test,
signature check, hash, compiler, linker, signing, phone operation, installation
or boot runs. Complete all migration source and the full obsolete-path audit
before building; installation and boot remain held for later authorization.
