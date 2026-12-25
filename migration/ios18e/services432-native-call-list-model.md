# Native call list model432

The independent service now has source for producing original legacy call-list
replies from actual fresh VOICE and UIM observations. The controller routes
GetAllCallInfo/GetNextCallInfo through an actual VOICE refresh, an authoritative
card snapshot, the observed-call UUID directory and the new native list model.
Its accepted-peer component remains unactivated: no main, launch job, Mach port
binding or service ownership handoff is selected.

The producer uses the original native CallState encoding for actual originating,
incoming, conversation, alerting, held, waiting and ended calls. Call-control
progress continues dialing. Disconnecting retains the previously observed native
state until actual end, matching the original driver's treatment. Incoming and
conference flags come from actual direction and multiparty fields. The original
LTE subtype flag is set only for the reviewed VOICE LTE mode. Network Active
does not assert DSP, audio route, PCM transfer or media readiness.

Raw QMI type, mode and state namespaces remain distinct. The primary
[VOICE enum definitions](https://github.com/linux-mobile-broadband/libqmi/blob/main/src/libqmi-glib/qmi-enums-voice.h)
and [message schema](https://github.com/linux-mobile-broadband/libqmi/blob/main/data/qmi-service-voice.json)
confirm VOICE LTE mode4 and IP call type2. The earlier wording “IP mode8” was
ambiguous and is corrected in source and the429 public record: NAS LTE RAT8
cannot assign a meaning to raw VOICE mode8. Other modes stay generic telephone
subtype without a GSM/CS/LTE rewrite.

UUIDs remain this service's addresses for actually observed call lifetimes.
Session, card, call ID and lifetime must match the actual directory. Timing uses
monotonic receipt observations and wall-clock conversion for the native wire.
Connected duration begins when this service first observes conversation/hold;
session time begins when it first observes the call. Adopting an existing call
does not recover its unobserved network history. No hardware timestamp or prior
call history is claimed. Unknown/setup/pre-alerting states and unsupported
emergency/provisioning/supplementary call policies return errors instead of an
empty or fabricated ringing/active list. Full policies remain required.

The original GetAll reply contains kCallArray. Original GetNext contains an
actual model plus its advancing cookie, or an empty dictionary at actual
exhaustion; it does not use Dial's kValid flag. The new copier owns bounded
containers and copies only reviewed field names/types. It checks16-byte UUIDs,
unique list identities, required native flags/times, cookie progress, UTF8 string
bounds and optional genuine boolean policy fields. Unknown fields, unsupported
type domains, malformed models and negative cookies are rejected. No name,
country, ALS or audio/end policy value is synthesized.

Native public list admission has a separate disclosure check. The original
GetAll/GetNext handlers inspect the live peer for spi category3 before emitting
phone number, call name and ISO country. Public1 admission, phone6, Calls.allow
or subscriber identity grants do not imply this disclosure grant. The peer
component now applies the original rule when owning the handler's result and
again after the reply queue hop. Unknown fields cannot smuggle protected data
through another key. The current real producer emits only a permitted actual
remote number; it has no name/country producer yet.

Controller startup/reopen creates the bounded peer component under the current
admission ticket. Stop immediately revokes it; generation/epoch and monotonic
observation checks reject delayed query/card callbacks. A stale observation
cannot overwrite a newer call model. Observers and queries update the same
queue-confined directory/model. Unsupported mutations still return an error.
The invocation additionally supports an exact-operation authorization guard for
the future mutation frontend. Actual QMI/IOKit errors stay intact internally;
the legacy errno field receives a deliberate POSIX mapping rather than raw
foreign error numbers.

This is source progress, not a completed telephone service. Native call
notifications, mutations, emergency/alternate and carrier policy, real media,
additional call fields, SMS/data/capability/personality inputs and coherent port
ownership remain unfinished. No old adapter is retired by this stage. Five old
injection rules and eleven patch-site files remain.

As requested, no compilation, linking, signing, tests or device operations ran.
Only source/ABI inspection, metadata parsing and whitespace checks ran. All798
previously deleted uninstalled products remain absent and there is no current
installable candidate. Build only after complete source migration and final
full-scope audit. Installation and boot still require later explicit authorization.
