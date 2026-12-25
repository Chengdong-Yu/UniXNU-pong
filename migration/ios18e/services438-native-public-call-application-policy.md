# Native public call application policy438

The subsequent [439 source correction](services439-native-legacy-event-routing.md)
supersedes this stage's registration, public wire-ID and public identity-disclosure
details. The actual RunningBoard query and bounded worker source remain selected.

The original CommCenter application-state request is backed by its own
ApplicationStateMonitor using RunningBoardServices. It obtains a real process
handle, reads its native task state and the FrontBoard visibility endowment, and
reads UIBackgroundModes/voip from the process bundle. Native daemon and non-XPC
phone/spi exceptions are separate from application visibility. Public events
156..161 additionally consult this application notification state; an entitlement
alone is not a substitute for that lifecycle policy.

The independent service now contains NativeApplicationPolicy. It uses the actual
accepted XPC connection's audit token, obtains the corresponding RunningBoard
process, and compares all token words. PID is only a lookup key; a reused PID,
different process instance, missing token or invalid handle cannot grant delivery.
It uses the selected original state descriptor and native state-query method,
preserving actual provider errors. Bundle lookup precedes the final state query
and the peer instance is rechecked after IPC. It neither trusts wire-supplied
process state nor writes an original process. The original framework's classes,
method types and libxpc exports are checked before use on the selected22G100 ABI.
The original service declares com.apple.runningboard.process-state. The eventual
independent service's coherent ownership/entitlement packaging must provide its
genuine required service authority; this stage selects no job or entitlement
package, and provider errors are preserved rather than bypassed.

Real daemon identity supplies the original unrestricted case. A running non-XPC
peer's live phone/spi grant and actual VoIP background mode supply the other
original exceptions. Otherwise actual visibility distinguishes foreground from
background restriction. Nonrunning/suspended state and unknown/error inputs
withdraw delivery; unknown is never treated as an unrestricted state. A fresh
native query runs for every public event send. There is no long-lived cached
foreground permission. System queries run on a separate work queue, with one
pending per peer and32 retained across server instances, including disconnected
queries until they really return. The IPC timer queue stays responsive; a
30-second pending query expires the peer without falsely canceling the native
system call. Returned observations must reach send within one second, with their
full audit identity and any phone-grant exception rechecked after the queue hop.
Continuous RunningBoard lifecycle monitoring remains
unfinished; this source does not claim proactive invalidation at every state
transition when no notification is being sent.

The existing actual call producer now pairs private status/subtype/identification
events with original public156/157/158. Native registration may record a real
background-restricted subscriber, while actual sends suppress its notifications.
Suppressed events are dropped rather than replayed on a later foreground state.
Suspension, unavailable state or process mismatch closes the affected peer.
Private events continue requiring live spi at registration, publication and send.
Removing a subscription does not require regaining a revoked entitlement.

The queue retains owned event/model records instead of already serialized
notifications. Original envelope serialization and number/name/country disclosure
now happen immediately before actual send, with a separate live spi check for
both event domains. Public registration supplies no identity grant. Each queued
event retains its own source timestamp; a newer publication cannot extend an
older event's freshness. Source age is checked again after native state IPC.
The existing one-latest publication,
128-event peer queue and one send/barrier limits remain. A barrier still does not
prove that the client consumed a notification or that call media works.

Public159..161, register-all/event masks, native command-error/cause/full event
domains and full call/carrier/emergency/multicall/audio integration remain
unfinished. So do SMS/data, personality/capability inputs, coherent native Mach
port/QMUX ownership and the other listed hardware/process migrations. No main,
job, endpoint takeover, original-client patch or process injection was added.
Five old injection rules and eleven patch-site files remain; none was retired
at this stage. The two separately recorded Sheng AW/MCM native file-page
corrections remain outside any claim of globally unmodified original code.

Current source is uncompiled under the user's complete-source-before-build
instruction. Only bounded native ABI/source inspection, metadata parsing and
whitespace inspection ran. No compiler/linker/signing, tests, device operation,
installation or boot ran. Deleted uninstalled products remain absent, and no
current migration candidate exists. Complete all migration source and obsolete
path audit before building; installation and boot still require later explicit
user authorization.
