# Actual native user APN preference input473

The carrier resource pipeline now reads the actual selected subscription's
user APN preference input through the original CFPreferences boundary. This
supplies real private inputs for the continuing default-GSMA/data migration.
It does not convert a missing preference into false UI APN availability,
choose a modem profile or replace the original native APN policy with a
dictionary-count heuristic.

Original DataAPNSettings inspection establishes the precise store and scope:
apns.per.iccid in com.apple.commcenter.user_apns, using CurrentUser and
CurrentHost. The selected ICCID is the actual stored subscriber key. The
legacy apns stuff preference is a separate input in that same scope. These
host semantics differ from PersonalWallet's AnyHost scope, so the own native
preference helper now takes an explicit host argument and every caller uses
its reviewed original value.

The own reader requires the actual original _wireless effective credential
and the same coherent private ICCID/card/channel input already used by
signed carrier selection. It obtains immutable bounded native property-list
copies twice, rejects changed modern or legacy trees, and rechecks the
credential. Malformed roots or subscriber entries preserve errors. Only the
actual current ICCID's dictionary and separate legacy dictionary leave the
private read helper; the multi-subscriber root is not returned or logged.
APN/authentication values remain private in-memory inputs, absent from native
IPC, logs, caches and persistent output.

The observation distinguishes native root returned, subscriber entry returned
and legacy entry returned, including actually empty dictionaries. A null
CFPreferences result remains an API observation, not proof of backing-file
absence. The original inspected migration/save paths can combine, remove or
persist legacy state. Those paths are not called or copied as mutations:
this stage does not merge the legacy dictionary into a selected effective
profile, delete it, migrate it, call SetValue or synchronize preferences.

The original UI APN availability property is a per-native-subscription map
published by the data module, which remains distinct from this stored input.
Actual effective APN and legacy/attach selection still need their genuine
producer contract. The GSMA default policy also reads MMS through the native
MobileHelper; this source does not substitute a different user's preference
domain for that helper. Missing-switch default admission therefore remains
unresolved until those actual policies are integrated.

The requested read tier shares original signed base/device/MVNO/Multimode and
GSMA-switch observations, exact pinned resource checks and the final actual
UIM slot/generation/channel/READY gate. Oldest source age remains45 seconds;
the first preference receipt and final queue hop remain bounded to one second.
All retained work stays inside the existing16 resource-task limit and
recursive configuration depth/work/memory budgets. No new worker, native
endpoint, job, package selection, SIM/radio mutation or process modification
is introduced.

Full effective APN/default-GSMA/MMS/carrier/personality/emergency/capability
consumers, WDS data and the remaining calling/SMS/ownership/hardware migration
remain required. Three old injection rules/eight patch-site files remain,
and the old kernel BSP activation compatibility path is still a final audit/
handoff item. This additional real input does not complete the objective.

Only source/ABI, Python AST, JSON/TOML, manifest/selection/retirement and
whitespace inspection run. Current source remains uncompiled/unlinked and
the independent service unactivated. Component count stays24; all798 deleted
uninstalled products remain absent and no current build candidate exists.
No test, native target function, signature check, hash, compiler, linker,
signing, phone operation, installation or boot runs. Finish all migration
source and the full obsolete-path audit before building; installation and
boot remain held for later explicit authorization.
