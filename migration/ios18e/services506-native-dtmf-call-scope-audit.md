# Native DTMF call-scope audit506

Current source follow-up: [508 per-call Type](services508-native-call-scoped-dtmf-type.md)
reconnects Type only to proof-qualified own call-model lifetimes. The incorrect
global producer stays deleted; Start/Stop/SendNow remain ENOTSUP. Status below
records this earlier source stage, not complete current DTMF behavior.

This round audits only libpong-ims18.dylib. Following the original selected22G100
queued server delegates further exposed a source error in505: its configured
Type was stored on the controller, while the original Type operation first
selects a call model and accesses that model's DTMF handler. The global producer
and all its successful read/write responses have now been deleted. This is an
audit correction before any build or deployment, not completed DTMF integration.

The original SetType and GetType queue callbacks walk the existing model vector,
use the same model predicate, and stop at its first accepted model. Their model
wrappers load the model-owned handler before reaching its32-bit store/load.
The native sign-extended readback describes that selected handler's value, not
a process-wide preference. An explicit setter from one call cannot authorize a
new call, changed card or reopened modem to inherit a global value.

Start and Stop use a different model predicate. Their loops may visit models
outside the first accepted one and suppress a second eligible target. A model
setter for that predicate can clear its actual DTMF queue when enabled; the
producer is called from actual active, held, merge and private-conversation
transitions. These facts do not establish that the target is the first active
QMI row, the only observed call, a caller-supplied UUID or an audio route.
The native model flag producer and complete queue/type/carrier policy still
need a genuine service implementation. No such inferred selector was added.

The existing exact property parser and actual phone6/SPI3/audit-backed legacy
boolean admission remain. All recognized Type/Start/Stop/SendNow operations
reach their typed handler, recheck real authority and return ENOTSUP while the
required target and queue producers remain incomplete. There is no successful
empty setter, Type result, default zero, fabricated unknown-to-value conversion,
persistence, retained controller property or automatic Burst/Continuous command.
The explicit owned QMI tone APIs retain their separate genuine handles and
permissions; this legacy frontend does not invoke them by guessing a target.

The505 record is retained as historical source work with this correction linked
at its top. Current README, migration matrix, future builder description and
focused/full audits reflect the removed global producer. The full source audit
now rejects that old ivar, Type output construction or native property handler
calling a guessed backend. It checks the actual original queued model selection
and handler wrappers as well as the already established wire, NULL, signedness,
authority and one-way/reply contracts. Raw Apple ABI evidence remains private.

Inventory remains30 components,72 recursively inspected userland code files,
three old injection rules and five patch-site files. IMS still has one server
patch source,13 static attach expressions, seven callback rows and zero original
client replacement targets. None of its five retirement conditions is complete;
no old rule retires. The original server/build/bootstrap/package/runtime paths
remain selected. All798 previously deleted uninstalled products remain absent.
The added public record makes694 manifest paths; no files are missing.

Only source, bounded ABI reads, Python AST/JSON/TOML, lexical delimiter and
reference/whitespace inspection are permitted here. Current source is uncompiled,
unlinked, unactivated and runtime unqualified. No tests, MIG, compiler, linker,
signing, original iOS function, modem/native command, device operation, install
or boot ran. Both original ABI inputs remain read-only. Full migration and
obsolete-path audit must precede building; installation/boot remain held until
later explicit authorization. Full carrier/emergency/call/media/SMS/data and
coherent jobs/credentials/native-port/exclusive-QMUX ownership work remains.
