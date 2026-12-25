# Native profile consumer evidence492

This round continues libpong-ims18. The actual WDS profile reader now retains
its complete internal client/card/frame provenance and validates it at the
controller's real consumer boundary. The491 read verified before/after state
inside the source but returned insufficient provenance for a later queue hop.
This change closes that gap without asserting native configured data readiness.

Each successful snapshot includes the actual owned WDS client allocation and
read operation, initial/final UIM observations, binding/list frame receipts and
both settings-pass receipts. Settings keep their first actual source time;
second-pass confirmation is recorded separately after complete TLV equality.
The reader does not fabricate counters, replace source receipts or retain
credential bodies in this evidence. Private UIM application bytes remain
internal and never enter logs, persistence or native IPC.

The validation function requires matching snapshot/source/card/channel fields,
actual WDS and UIM allocations, current ready selected application and unchanged
UIM client identity. The final UIM receipt must advance from the initial status;
the current consumer sample may equal or follow that final receipt. It verifies
strict WDS frame order and nondecreasing actual times: initial binding/list,
first settings pass, complete second pass, final list/binding, then final UIM.
Profile indices and payload bounds are rechecked. All second-pass records must
follow the complete first pass. Known empty inventory is still valid when its
actual before/after/card evidence is complete.

The snapshot's oldest receipt must exactly agree with these actual sources.
A later card sample or equal second read never renews profile age. After full
validation the helper can return actual WDS/UIM receipt dependencies suitable
for a later transport admission check. These are evidence only: they confer
no native peer/user authority, carrier approval, profile selection, native APN
purpose, configured context or network-start permission. They also cannot
promise an atomic modem configuration transaction.

The source validates this proof before publishing. Starting another read,
read failure, expiry and stop withdraw both profiles and proof together. The
source still owns the real transport lifetime and lease bounds from491. Evidence
adds only two already bounded UIM records and fixed frame metadata to the
existing bounded profile payload; it is not an unbounded history or identifier
cache. Late callbacks remain guarded by the original read/session epochs.

The controller's existing internal read API now resamples the authoritative UIM
after the WDS completion and validates the proof against that current state.
It checks its accepted lifecycle epoch around both queue hops and immediately
before the successful callback. Stop and reopen invalidate old tickets;
controller destruction is detected through weak ownership. The lifecycle epoch
now rejects exhaustion and never wraps, so an old read cannot become current
again. An additional sixteen-call consumer lease is admitted before WDS
submission and remains owned through the last UIM callback, including pending
results after controller destruction. Single-shot completion and allocation
errors preserve that lease until actual callbacks release it. Allocation-failure
and actual producer errors remain single errors.
No new native wire method or class exposes the proof or receipt dependencies.

This is actual consumer-side read admission, not a replacement for complete
native data/call policy. The independent query/notification contracts still
lack complete genuine carrier, filtered emergency APN and configured-data
sources. The old original CommCenter server code remains selected until the
whole native service and ownership handoff exist. No old hook or kernel policy
is relocated here, and no modem or native client function is executed.

Focused and full source audits cover actual frame capture sites, receipt/time
ordering, valid known empty state, output/card bounds, proof withdrawal, source
publication and the real controller/UIM consumer sequence. They also recheck
all remaining old IMS source/build/bootstrap/package/runtime/kernel selections.
There are27 own components,670 manifest paths, three old rules and five patch
files. No old rule retires. All798 deleted uninstalled products remain absent.

Source is uncompiled/unlinked and the independent service unactivated. No
candidate is built. Only bounded source/ABI/primary-schema, AST/JSON/TOML,
manifest/reference, lexical structure and whitespace inspection runs. No tests,
compiler/linker/signing, target/signature/hash execution, phone operation,
installation or boot runs. Finish all migration and obsolete-path audit before
building; installation/boot still need later explicit authorization.
