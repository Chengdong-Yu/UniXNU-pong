# Native UI Attach APN default input476

The carrier pipeline now retains the original legacy Attach APN input and
read-only UI composition for its explicit native subscription slot. It also
uses the actual native availability predicate where the current inputs prove
its result, completing more of the GSMA default-input policy without claiming
the remaining carrier-purpose policy or GSMA resource is already applied.

Original APN_StorageMgr inspection establishes a map keyed by native
subscriber::SimSlot. UI_APN_StorageImpl::apply clears and rebuilds the retained
APN list, then publishes true when that retained list is nonempty or its
typed Attach APN dictionary is non-null. A genuinely empty Attach APN
dictionary therefore still supplies native presence. Nonempty APN arrays
pass through purpose, carrier editability and other filters before retention;
raw dictionary/array count cannot replace those predicates.

The selected original parent uses native slot1 for MMS and slot2 for MMS2.
The same native slot selects legacy Attach APN key UI or UI-2. The own pipeline
uses that reviewed explicit native policy-key contract and checks it again
against the MMS observation. QMI physical slots and provisioning bindings
remain separate. Earlier private checkpoint references to a SimType map were
corrected by the actual native property-source RTTI, which proves SimSlot.

The original AttachAPNDevicePersistentCopyValue export delegates to the native
com.apple.commcenter.attach_apn preference domain. Its actual import slots
were matched against CoreFoundation exports, confirming CurrentUser/AnyHost.
The own reader uses that public CFPreferences boundary under the same actual
_wireless credential, keeping it distinct from modern UI APNs' CurrentHost.
The original exported UI and3GPP key values are resolved with exact module/
build checks. No opaque private return object, image offset or cross-user
namespace guess is invoked.

Two reads must retain equal modern per-ICCID, legacy UI and legacy Attach
preference trees. The own immutable composition follows the inspected read
order: actual current subscriber values, then the typed legacy3GPP Attach
dictionary, then incoming legacy UI keys replacing existing values. This
models the read input without running the original migration/save paths,
deleting legacy data or writing preferences. Each original source remains
separately retained. Native carrier-derived APN-editability metadata added
by a save remains required before complete nonempty-APN policy is claimed.

The result is known true from actual typed Attach APN presence. It is known
false only when complete slot-scoped inputs show no Attach APN and an
actually absent or empty APN array. A nonempty APN array with no Attach APN
stays unknown until its real purpose/editability policy exists. Malformed
objects preserve errors rather than becoming absent or false. Older raw
preference APIs that have no reviewed native slot retain unknown availability.

For a missing wallet switch, actual UI availability prevents default GSMA.
Known UI absence plus successful actual null/empty mobile MMS permits only
the default inputs. This DefaultInputsPermitOverlay state is separate from
parent eligibility, signed GSMA resource selection/composition, activation,
personality, modem success or a native call-capability response. Explicit
observed user switches retain their original precedence. Full positive
nonempty-APN and other carrier/APN consumers remain required.

The shared preference helper now captures the receipt immediately after each
actual CFPreferencesCopyValue return, before parsing, copying or later reads.
Wallet and user-APN results retain the oldest such receipt. This corrects the
earlier end-of-read timestamp, which could renew an older input while a later
read or parse was still running. Current resource/UIM/signature checks and
one-second preference/final-queue bounds use the actual first receipt. Existing
task, configuration, depth and memory bounds remain in force.

No original process modification, native endpoint, job, package selection,
subscriber-value log, persistent cache, preference write/synchronization,
SIM/radio mutation or interactive device operation is added. Full APN purpose/
editability, GSMA/global/default/country/activation/personality/emergency/
capability consumers, calling/SMS/data/ownership/hardware and obsolete-path
retirement remain unfinished. The old kernel BSP activation compatibility
path stays in the final kernel-selection audit and coherent handoff scope.

Only source/ABI, Python AST, JSON/TOML, manifest/selection/retirement and whitespace
inspection run. Current source remains uncompiled/unlinked and the independent
service unactivated. There are25 components, three old injection rules/eight
patch-site files and no current candidate. All798 deleted uninstalled products
remain absent. No test, native target function, signature check, hash, compiler,
linker, signing, phone operation, installation or boot runs. Complete the full
source migration and obsolete-path audit before building; installation/boot
remain held for later explicit authorization.
