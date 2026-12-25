# services529: original-system source-retirement milestone

The latest userland cleanup has reached its source-audit milestone. Active
staging no longer modifies original Apple executable/configuration/job/cache/
catalog/resource/preference files. The installed old402 system has not been
changed by source work; its replacement requires the authorized clean install.

Reviewed write boundaries:

| Source | Write boundary |
| --- | --- |
| native runtime/preparer | Explicit owned `/pong` files and new standard Pong HAL/Metal bundle names; stock destinations excluded |
| restore Data seed | Exact unchanged original template copied into owned manifests, then absent entries on fresh Data; no custom preference/migration/timezone policy |
| SystemOS copier | Original files/owners/modes retained; ordinary filesystem storage representation, no code/resource edits |
| native app registration helper | Native LaunchServices requests only; direct IconState/placeholder moves removed; unactivated |
| independent cellular sources | Genuine owned driver/native APIs; no foreign image/method modification; unactivated; IMS adaptation paused |
| REC updater | Owned-only additions, rejects old modified-system deployment receipts |
| clean installer | New complete OS/SystemOS/Data generation, new actual UUID and matching build, directory committed last |

Deleted25 obsolete source/seed files; retired all three runtime injection rules
and the native instruction-page replacement engine in prior audited stages.
Native launchd/config/tasks remain original. The ramdisk/Restore substring trigger
is removed. True UUID-bound read-only union and canonical Cryptex VFS views
replace host-written aliases. Native bindfs metadata stays original. No original
cache deletion or original instruction write was moved into the kernel.

Kernel false activation/provisioning/SIM acceptance, discarded carrier-file
success and nonexecuting Apple PBL/Sahara download/profile paths are removed.
Physical QMUX/PAS/UIM and real errors remain. Native development classification
is bound to actual read-only system devices; universal dyld override flags are
retired. These are explicit development-port policies, not Apple trust-chain or
hardware-functionality claims. Existing development bootarg-state bit names,
AppOS/ExclaveOS and unavailable hardware remain qualification limits; no unknown
provider is reported as functioning.

Recorded checks: source AST/JSON/TOML, all manifest paths, obsolete imports and
patch markers, selected patch parsing, exact source application to affected XNU
copies, direct file-write boundary review, kernel/source delimiters, root and
changed driver whitespace. These are source audits, not tests, a compile, image
verification, native function execution or device qualification.

Next is the explicitly requested UniXNU upstream integration preserving dirty
work. Only afterward create fresh actual Data, select its UUID, build matching
inputs, clean-install and boot. No intermediate candidate or device write has
been produced. The complete hardware/native functionality goal remains open.

## Upstream worktree integration

Integrated UniXNU upstream630b85a after its rewritten main history, resolving206
conflicted paths. Latest published catalogs and reviewed build/runtime interface
updates are retained; the local PongPlatform24 registry entry and all nine
pre-existing local component heads/states remain intact. No unmerged paths remain.
Python AST/TOML, affected patch format and staged whitespace checks pass. The
merge is staged without a new commit, preserving the earlier no-commit preference.
No new upstream userland mutator is selected by Pong's explicit native recipe.
Fresh Data creation is the next preparation step; no compiler or device write
had started at this integration checkpoint.
