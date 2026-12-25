# Coherent actual carrier input447

Original native carrier matching evaluates full IMSI prefixes, GID1/GID2 and
ICCID qualification. Matching and configuration loading are distinct: candidate
scoring, system/user preference, bundle identity/version, device/MVNO/multimode/
GSMA overlays and signature handling appear in separate parts of the original
producer. A PLMN-only symlink or raw SPN cannot establish the resulting policy.
This investigation identifies those remaining dependencies without selecting a
default bundle, copying an internal REST model or calling a native image offset.

The independent UIM producer now supplies a compound read of the actual private
matching inputs through readCarrierIdentity. It starts with physical CardStatus,
binds the current slot/card/application/channel generation and observes the full
actual service table. New real file requests read ICCID and IMSI; EF_AD supplies
the actual home-network prefix. Only GID1/GID2/SPN services observed as available
are read. A service marked unavailable remains an explicit table observation,
with no forbidden file request. Missing table bits, failed permitted files and
other required read failures abort the result; they do not become absent carrier
qualifiers or guessed defaults.

The compound operation reuses the existing bounded per-file extent, service-table
and CardStatus lifecycle. An older in-flight carrier-file result predating the
compound table is rejected. After the file work it confirms the full table bytes
and application type, submits new ICCID and IMSI file commands and compares their
full returned digits, re-reads EF_AD and compares its home codes, then submits a
new final CardStatus command. Identifier confirmations cannot borrow another
reader's earlier in-flight identity result. Every continuation checks the current
operation, physical slot, card/application/channel lifetime and deadline.
Changed observations remain errors, and delayed completions cannot satisfy a
later operation.

One compound operation coalesces its callers. All identity, home-network,
carrier-file and compound waiters share16total positions, including one internal
work reservation. Starting a new compound operation therefore needs two free
positions. The reservation is lent to an actual shared file callback while that
callback occupies the corresponding position; it is restored only for the same
live compound operation. This avoids admitting enough waiters to strand the
operation before its next child read. Existing per-file coalescing remains the
single reader for each optional file kind.

The result expires45seconds after its oldest table/file observation. The complete
operation also has an absolute45-second deadline checked during continuations
and the existing local expiry timer. New callers and periodic card-status renewals
cannot extend it. Each actual wire request retains its original timeout; no
mutation retry or device restart is introduced. These checks establish bounded
read evidence. They do not promise an atomic SIM snapshot, prevent a later OTA
change or complete native refresh-event handling.

The result retains actual ICCID/IMSI only within the owned read and its internal
completion. It contains the real physical slot and observation generations,
explicit optional-service permissions and only actually read values. It is not
Apple's activation CarrierID or a generated subscriber-personality UUID. No native
wire class, endpoint, notification, log field, persistent cache or public identity
grant is added. Existing native per-field queries and their grants are preserved.
The service-table reader is shared behind internal operation guards; those guards
are separate from the unchanged native peer entitlement checks.

The candidate grammar and scoring investigation remains private ABI evidence.
No candidate scorer, signed overlay, native configuration, emergency APN or full
six-field call-capability producer is claimed complete. The full carrier consumer,
refresh/lifecycle integration and coherent independent-service ownership remain
in scope, along with all remaining calling/SMS/data/media/hardware work. Three old
injection rules and eight source files with patch sites remain; this stage retires
no additional old runtime rule.

Current source remains uncompiled and unlinked. Only source/native ABI inspection,
Python AST, JSON/TOML, selection/retirement and whitespace checks run. No tests,
signing, native function execution, device access, installation or boot run. All798
previously deleted uninstalled products remain absent. Complete all remaining
migration source and the full obsolete-path audit before building. Installation
and boot remain held until later explicit authorization.
