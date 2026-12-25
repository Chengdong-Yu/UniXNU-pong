# Native DTMF ordered selection510

Current source follow-up: [511 native incoming continuous tones](services511-native-incoming-continuous-dtmf.md)
connects original Start/Stop for a reviewed MT/nonzero-Type branch with actual
peer authority, protected QMI submission and release proof. Remaining branches
and SendNow stay incomplete; the text below records the earlier510 stage.

This round continues only libpong-ims18.dylib. It implements the original Type
delegates' ordered selection and known no-selection cases, and identifies the
separate ordinary-key queue. Source remains uncompiled/unactivated; no tone
sending or native service takeover is enabled by this round.

Original Type Get/Set traverse the owned model vector and use the first eligible
model. The delegates do not reject that model merely because it has ended.
The own producer now retains model construction order separately from native
list/cookie order: surviving owned models keep their positions and new records
append in their actual construction order. Removed records drop their entries;
context/sampling withdrawal clears the order along with records. The context
history which prevents read failures from re-opening initial admission remains.
Known creation paths still introduce only one unambiguous new model; ambiguous
batches retain unknown eligibility, so their arbitrary relative order never
selects a Type target.

One common validator requires known/fresh actual scope, the existing eligibility
proof, nonzero generations, at most32 records, a complete unique construction
order, known eligibility for every row and exact model session/card/lifetime.
It uses bounded local lookups without native IPC or additional allocations.
Only after that validation does the target lookup return the first eligible
record in construction order. A retained ended record may therefore own the
local Type setting, as in the original delegate contract. This does not identify
a Start/Stop receiver, claim a call is active, report tone delivery or transfer
an ended record's configuration into another call. Actual full record retention
and selection-transfer policies still need their remaining native producers.

When all validated eligibility values are false, or the validated model vector
is empty, the original queued Get leaves its initialized0 result unchanged and
Set changes no handler. The own scope is now named no-selection rather than
no-model. Its scalar policy, actual native controller paths and under-lock
recheck use that meaning. This result does not assert there are no hardware
calls: an active but unselected model can exist. Unknown eligibility, invalid
order, stale data, failed reads or missing configuration of a selected model
remain errors. They never become the no-selection0 result. The no-op setter
retains no value for a future call.

The obsolete own dtmfTypeHasNoModel and nativeEmptyDtmfType22G100 APIs were
removed from active source rather than kept as aliases. Current future builder
and matrix descriptions use the new semantics; earlier records remain historical.
Constructor/Setter provenance remains per exact model. Native peer authorization,
actual VOICE/UIM prerequisites, current observation/card check under the
exception-safe lock, output admission and final signed32/source-age/shape checks
are retained. No new native wire fields, native image modifications, job, Mach
endpoint or bootstrap/package selection were added.

Ordinary-key investigation found the actual DtmfHandlerInterface implementation,
its virtual methods and the CallController-owned weak delegate. The ordinary
method enqueues one byte and calls its queue processor; that processor is gated
by an internal stop-sent flag. It invokes the actual controller Start delegate,
sets a timer and later invokes controller Stop. The concrete factory supplies
400 and timer construction multiplies it by1000 before the timer-service call.
The timer unit and final stop-sent producer still need their full contract;
these numeric arguments alone are not a waveform-duration guarantee.

The actual delegate routes to the same no-UUID CallController Start/Stop methods
already traced, which use a different model condition from Type. This is not a
direct finite QMI Burst path. The identified Stop QMI response callback inspects
its real error and logs failure; that callback alone does not establish the
source of the queue's stop-sent notification. No internal flag, timer expiry or
successful local submission may be copied as proof that hardware stopped or an
uncertain tone owner was released. Existing own backend matched replies,
no-write proofs and quarantine rules remain unchanged.

A separate actual QMI parser branch was also located: the3GPP CONVERSATION path
passes the activity boolean through its delegate, with an originating/FWIM
policy branch and an incoming direct branch. These observations do not by
themselves finish carrier/media policy or justify a universal receiver inferred
from a sole QMI row. Start/Stop/SendNow still return ENOTSUP and acquire no507
lease or hardware command. Their real target, carrier/default mode, queue,
completion and coherent native ownership remain full-scope work.

Focused/full audit checks construction-order retention/removal, complete role
validation before lookup, first-match behavior including ended records, known
no-selection versus unknown, active old-symbol retirement and all retained
source/peer/reply and old-injection paths. Inventory is30 components,72 recursive
code files,698 manifest paths with no missing files, three old injection rules
and five patch-site files. IMS has one server patch source,13 attach expressions,
seven callback rows and zero client replacement targets. No old rule retires;
none of its five complete retirement conditions is satisfied. All798 deleted
uninstalled products remain absent.

Only bounded source/ABI, AST/JSON/TOML, lexical/reference/whitespace inspection
ran. This is not C++ semantic, runtime or hardware qualification. No tests,
MIG/compiler/linker/signing, original target function, modem/native request,
device operation, install or boot ran. Full migration and obsolete-path audit
must precede building; install/boot remain held until later explicit user
authorization. Full carrier/emergency/call/media/SMS/data/native ownership and
the other remaining injection items stay in scope. Raw ABI dumps remain private.
