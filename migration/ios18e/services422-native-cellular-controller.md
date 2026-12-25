# Native cellular controller422

The permitted independent service now has an own controller that assembles
the actual QMUX/UIM/IMS session and original CoreTelephony read listener. The
session observer forwards real state changes, card/application revocation and
expiry to the listener. No original process is used as a command trampoline,
and no class method, result or executable page is replaced.

The caller must provide modem subscription binding, physical UIM slot and native
CT slot separately. There is no default mapping between these identifiers and
no board mapping is selected by this change. The controller bounds admission
to one queued or in-flight start/reopen operation. Stop cancels an outstanding
completion and advances the controller generation; an old callback cannot
complete a newer operation.

Admission tickets and queue submission share a short lock with stop. A canceled
queued start completes with ECANCELED, and neither its rejection nor an old
callback can release a newer admission. This preserves the bound when callers
invoke start/stop/reopen concurrently.

Reopening is explicit. Session stop and start enter the same session queue;
their channel close and open enter the same transport queue in that order.
The native IOServiceClose therefore runs before reopening. Existing read leases
remain retained through actual completion/abort callbacks, and the eight-lease
bound can reject further attempts. No early buffer release, modem reset,
automatic retry or reboot timer is introduced. Stop merely enqueues withdrawal
and logical close; it does not return a fabricated physical-close completion.

The listener retains the latest accepted observation for newly accepted peers.
Starting/reopening raises its minimum session generation and clears that cache;
late old observations cannot refill it. Stop invalidates peers and clears the
cache. The existing peer queue coalesces delivery. Known supported IMS state
can be replayed to a newly registered notification subscriber; stale or unknown
state still cannot become an invented deregistration event.

Controller startup reports the actual session setup/query result. A successful
query can still omit optional fields; native handlers continue to return an
error for unknown required state. Neither local listener activation nor session
setup proves Mach service ownership, registration, calls, media or data. Actual
startup errors leave the read endpoint able to report unavailable state; a
caller must explicitly reopen after resolving a lifecycle failure.

All seven components compile and the framework-linked arm64e library links and
signs. The controller is not selected by a main program, launch job, bootstrap
rule or runtime package. It has not been activated and has opened no device.
Coherent service-port ownership, full subscription identity, card-triggered
reopen policy and remaining legacy/native call/SMS/data operations still require
implementation before the old adapters can be retired.

Five old injection rules and eleven source patch-site files remain. The current
kernel416 and complete protocol4 Metal bundle412 are retained. There was no
installation, boot, phone action, test suite, benchmark, image hash/readback or
full backup. Native behavior remains device-unqualified and deployment is held
until a later explicit user instruction, including after migration and audit.
