# Native DTMF submission and lifetime513

This round continues only libpong-ims18.dylib. It corrects a native Type-assignment
side effect in the new service before any build: writing a local Type could
revoke the authorization retained by an already-submitted tone and trigger
cleanup. The original model wrapper reaches a plain32-bit field store, with no
Stop operation. Source now distinguishes admission of a new write from the
lifetime of its actual owned operation. No old injection rule is retired.

The model setter reports whether the raw32-bit value actually changed. It
initializes that output false before all target/scope/freshness validation and
sets it only on a successful write to the exact model. Constructor-to-Setter
private provenance still updates on every successful explicit setter. Writing
Type0 over Type0, or the same other raw pattern, no longer increments the
submission configuration epoch merely because a setter ran. A real raw value
change still increments it, subject to the existing nonwrapping bound. The
changed flag stays inside the own model/controller boundary; native replies,
model fields and wire types remain unchanged.

For example, a pending Start planned under Type0 stays valid after an actual
same-value Type0 setter. A change from Type0 to Type1 before its actual IOABP
write withdraws that stale plan; it does not submit under the wrong setting.
Once a Start was actually submitted, a later local Type assignment is not
itself a Stop request. Its already-owned operation retains the setting/policy
which was checked at that submission boundary. A later explicit Stop still
addresses that actual owned handle rather than inventing an operation from
the current Type. Actual response/ownership uncertainty remains separate.

The controller therefore creates two real guards. The submission guard checks
the exact captured configuration epoch plus the lifetime guard. The lifetime
guard checks the actual native peer/RunningBoard authority, current controller
admission, explicit pending Stop cancellation and an independent source epoch.
It excludes the mutable local Type configuration epoch. Actual unknown/failed
VOICE publications advance both epochs before the controller queue hop, so
source withdrawal still cancels a pending Start and revokes the retained owned
operation. Peer/process/controller withdrawal and explicit cancellation remain
in force. Neither epoch can wrap or be renewed from a cached observation.

The native backend API now requires both guards. It rejects a missing lifetime
guard before admission; its existing enqueue path requires the submission guard.
After actual supported-message/new-call/UIM/receiver policy checks, the owned
native tone retains the separate lifetime guard. Immediately before actual
Start29 IOABP submission, the channel callback invokes the captured submission
guard and separately rechecks the native retained lifetime guard. A captured
immutable native-path flag preserves the generic APIs' original single check.
It still requires the actual mutation ticket, source ages, exact VOICE
receipt fence and UIM dependency. A durable lifetime guard alone cannot admit
a write planned under an old configuration. Conversely a later configuration
assignment cannot be mistaken for peer/source loss of the actual submitted
operation. Existing generic explicit tone APIs keep their original single-guard
behavior; only this reviewed native property boundary supplies the split.

Both native guards are cleared from mutation state at completion and before the
next operation. The actual tone owner keeps its own retained lifetime copy.
Existing release-only proof, no-write/negative/unknown result distinctions,
independent same-peer Stop, pending cancellation, bounded owner/quarantine and
client/channel shutdown rules remain unchanged. This does not claim that an
accepted Start delivered audio, a revoked intent physically stopped a tone,
or a local timer released unknown ownership.

The planned originating-call investigation also found an important source
boundary. Original SupportsFlashInfoCallTimer reads the complete carrier key
and returns false when the original controller says RoamingResult4. The actual
RoamingResult table names unknown, not-registered, invalid MCC, invalid ISO,
roaming and not-roaming. Its producer flow computes home/network ISO, carrier
MCC overrides and roaming/entitlement exceptions before publishing results.
The raw NAS ON/OFF roaming byte is therefore not established as the native
result used by this gate. No such direct conversion, false carrier capability
or originating-call shortcut was added. MO/FWIM still needs its actual complete
carrier/native roaming producer, rather than copying the old flash-info hook.

Current metadata and positive source audit reflect the guard split and actual
changed-value reporting. Audit checks the original model-to-handler plain store,
failed/same/changed setter outcomes, separate source/configuration epochs,
both guard arguments and resets, real write-boundary use, retained lifetime
fallback for existing generic APIs and all prior native peer/source/fence/owner
and old-injection paths. The raw-NAS shortcut is explicitly forbidden. Inventory
is30 components,72 recursive code files,701 manifest paths with no missing files,
three old rules and five patch-site files. IMS remains one server patch source,
13 attach expressions, seven callback rows and zero client replacement targets.
No old rule retires; none of its five complete retirement conditions is met.
All798 deleted uninstalled products remain absent. There is no current build.

The native incoming Type0/nonzero3GPP/LTE source path remains partial. MO/FWIM,
multicall/conference/other receivers, ordinary key/pause/SendNow, full carrier/
identity/native provider and coherent main/jobs/credentials/ports/exclusive-QMUX
ownership are still required. Full model order/transfer/retention/recovery and
the other injection/hardware items remain in scope.

Only bounded source/ABI, AST/JSON/TOML, lexical/reference/whitespace inspection
ran. Source is uncompiled/unlinked/unactivated and runtime unqualified; no C++
semantic or hardware/native-client/media validation is claimed. No tests,
MIG/compiler/linker/signing, original iOS function, modem/native request, device
operation, install or boot ran. Full migration and obsolete-path audit precede
building; install/boot remain held until later explicit user authorization.
Raw original ABI evidence stays private.
