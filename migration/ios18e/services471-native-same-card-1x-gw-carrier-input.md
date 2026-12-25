# Same-card1x/GW carrier input471

The private carrier input now collects the actual selected card's provisioned
1x roles alongside its existing GW identity and carrier files. This connects
the confirmed file reader and original exported decoder to the real resource
pipeline. The actual role indices remain distinct from native subscriber
field selectors and activation/personality selection.

Each primary/secondary1x role is inspected from the same retained actual
CardStatus context. An unassigned or foreign-card index stays recorded in
that context and does not trigger a read of another card. A local role uses
its exact observed READY RUIM/CSIM application and the confirmed6f22 reader.
The raw file must retain the same binding, card/channel generations and fresh
receipt after the compound observation began. A programmed file is decoded
through the reviewed original22G100 export. An unprogrammed file stays present
with no decoded IMSI; real file/decoder failures abort instead of becoming
absence or an ordinary-GW fallback.

The compound reader lends its already reserved internal callback slot to
the actual shared1x operation. It restores that slot only when the callback
really completes, keeping the existing16-total waiter bound. After both roles
have been observed, the original compound confirmation repeats the GW service
table, ICCID, IMSI, EF_AD and a new CardStatus command. Every stage checks the
same complete selected context, operation, absolute deadline and oldest source
timestamp. No newer confirmation renews the original observation age.

Alias/MVNO/Multimode scoring now validates actual1x role-to-file presence,
programming metadata, decoded string shape, application binding, generations
and receipt order as part of that private input. A local role with an error
or missing file cannot be represented by an empty optional. The actual1x
identifiers remain transient private input; no returned resource score or
native notification contains them.

For a requested Multimode layer with actual candidates, a confirmed primary1x
application can now pair with the actual selected primary GW application on
the same card. They must be distinct applications; a different local secondary
1x assignment or an additional unresolved RUIM/CSIM application still requires
its genuine selection policy. The actual GW IMSI/GIDs remain the matching
input, corresponding to the original Gw* route. The paired1x identity is
retained privately and never substituted into ordinary GW scoring.

An actually empty candidate set still needs no identity route. Known ordinary
GW and confirmed paired primary1x/GW are recorded separately. This replaces
the earlier blanket rejection of every local1x application only where the
real paired source now exists. It does not choose a native activation/NV
personality or assert the parent Multimode eligibility gate. Those policies,
GSMA/global/default/country layers, emergency APN/personality and complete
six-field call-capability consumers remain required.

The new source does not use the legacy kernel Apple BSP activation bridge's
readiness-derived activation/provision/accepted constants as a carrier or
identity proof. That existing compatibility bridge must be included in the
final kernel-selection/obsolete-path audit and coherent service handoff.
No new process modification, endpoint, job, persistent cache, subscriber log,
PIN attempt, SIM selection/write, modem reset or mutation retry is introduced.

Only source/ABI, Python AST, JSON/TOML, manifest/selection/retirement and whitespace
inspection run. Current source remains uncompiled/unlinked; the independent
service remains unactivated. There are still24 components, three old injection
rules/eight patch-site files and no current build candidate. All798 deleted
uninstalled products remain absent. No test, native target function, signature
check, hash, compiler, linker, signing, phone operation, installation or boot
runs. Full migration and obsolete-path audit precede building; installation/
boot remain held for later explicit authorization.
