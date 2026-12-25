# Native observed dial reply435

Original ordinary CTCallDial sends explicit callTypes0 and Normal source mode0
through the legacy Dial request/reply interface. Emergency and other call types
use distinct native intent. The new source routes only this reviewed ordinary
number intent through actual VOICE refresh and modem automatic call selection.
It does not force a CS bearer or infer an IMS/emergency policy from another enum.
Missing/special call types, relay/screening, MMI/USSD and service strings return
errors until their genuine paths exist. A second live call is rejected at the
final prerequisite check, before the existing receive-order fence and driver
write, instead of silently applying an unimplemented multicall policy.

The backend now correlates an actual Dial ACK with a subsequent real outgoing
call lifetime. Immediately before submission it preserves the current call
lifetimes. A successful post-command observation must contain the returned call
ID, report an outgoing non-ended call and carry a lifetime absent before the
write. The numeric call ID alone cannot associate a previous call or a reused
call with this Dial. Existing real card/session prerequisites, live exact-operation
authorization, freshness checks, same-client processed-frame fence and post-command
reconciliation remain in force. No automatic mutation retry is added.

The controller then obtains current VOICE and UIM snapshots again and resolves
the exact new handle into the observed-call UUID directory. It rejects expired,
changed, superseded or missing call/card observations before constructing a
reply. Only this current observed outgoing call produces original kValid=true,
16-byte UUID data, native call flags and actual service observation start time.
The selected original client retains the dialed number from its request and
constructs its own native CallRef. No original client memory or factory is patched.

The original native factory explicitly treats MCC65535 as unknown and omits its
country string. An absent MCC defaults to0 and formats as000. The Dial reply now
uses that reviewed native unknown sentinel until an actual serving-country
producer exists. No country, label, subscriber identity, connected duration or
audio completion is invented. A matching ACK without a fresh observed call,
unknown setup state, timeout or failed reconciliation cannot become a successful
native call object. Such an error does not assert that an already accepted modem
command was undone or safe to repeat.

This source still needs full emergency/alternate/carrier policy, voicemail,
multiple-call/source routing, actual audio/media and complete native event/error
domains before activation. A supplied source identifier remains immutable intent
for that unfinished audio integration; no audio route success is claimed. Native
public notification policy was also inspected: original states distinguish
unknown, no restrictions, foreground/background and restricted observations. Its
actual application-state producer remains to be connected; public events remain
unimplemented rather than receiving a caller-created unrestricted grant.

No compiler, linker, signing, tests or device operations ran under the build hold.
Source/ABI inspection, metadata parsing and whitespace inspection ran. No native
port/main/job or coherent ownership handoff is selected. All798 deleted
uninstalled products remain absent, with no current migration candidate. Five
old injection rules and eleven patch-site files remain; no adapter is retired by
this stage. Complete the entire source migration and retirement audit before
building. Installation and boot still require later explicit authorization.
