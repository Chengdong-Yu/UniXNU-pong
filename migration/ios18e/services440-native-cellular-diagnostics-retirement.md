# Native cellular diagnostic contract and health-adapter retirement440

The subsequent [441 satellite retirement](services441-native-satellite-interface-retirement.md)
removes the remaining satellite adapters listed in this stage's source snapshot.
The native diagnostic contract and restored health consumers remain selected.

Original CoreRepair and Settings consume different native inputs. CRBasebandStatus
reads the BasebandFailed flag through the original component-health preferences
path. Its baseband status implementation is independent of the general component
authentication path. Original mobilerepaird owns the system-health preference
writer and its normal repair/followup policy. Settings asks CoreTelephony for
cellular diagnostic status details and derives its own health UI from the reply.
Replacing these client methods with fixed values bypassed those native inputs.

Selected native metadata proves that checkCellularDiagnosticsStatus: belongs to
CTXPCServiceRadioInterface, replies with two signed64-bit values, and has no
NSError slot. The original selector-entitlement initializer assigns it spi3.
Original CoreTelephonyClient uses its synchronous proxy error handler separately
from that numeric reply. Original CommCenter looks up its optional
DiagnosticsService. When that service is absent it sends status0 with diagnostic
code-3. The latter has the original native name "Internal error"; this branch
describes unknown status with an absent diagnostic service, not a passed assessment. The
different diagnostic states for unavailable, unsupported, no issue, baseband
dead, eUICC firmware failure and RFFE failure retain their native meanings.

The independent listener now implements that exact selector/reply/admission
contract. Its actual component inventory includes UIM/NAS/IMS/VOICE and no Apple
DiagnosticsService producer. It therefore reports the original optional-service
absence result. A successful physical modem startup is not promoted into a
passed Apple diagnostic or component-authentication result. Invalid admission,
closed peer or exhausted request capacity invalidates the connection, preserving
the original client's separate error path rather than inventing an NSError
reply argument or replacing an error with an unknown-state success. Live spi
is checked at admission and again before reply; existing32-peer/8-request bounds
remain. No actual diagnostic backend or hardware assessment is claimed by this
source contract.

The old health implementation is removed: CRBasebandStatus failure predicate
replacement, direct predicate code patch, Settings health-query method/entry
replacement, CoreRepairUI baseband-list omission, baseband followup replacement
and subclass UI overrides. These original consumers execute their native code
again. Actual failed component records and the original mobilerepaird writer
remain authoritative. This migration clears no preference, failure latch,
diagnostic log, authentication data or subscriber data.

Only the existing two satellite Settings entry modifications remain from the
former combined library. They move unchanged in purpose to
native_satellite_ui18.c/libpong-satellite-ui18.dylib, scoped to Preferences alone
under an explicitly pending satellite marker. They remain process modifications
requiring their own real native replacement. No new satellite success/capability
provider is introduced. SpringBoard, mobilerepaird and corerepaird are removed
from that bootstrap rule. The old cellular_health18.c, health build/stage helpers
and --skip-apple-cellular-health selection are removed.

The future native updater and preparer retire the old health library and policy
marker. The REC writer rejects stale runtime input before target filesystem I/O;
the preparer rebuilds current runtime output and retires the old files in its
explicit independent local OS copy.
The new satellite-only names identify the remaining work; they do not turn an
old process patch into a completed native migration. There are still five rules
and eleven patch-site source files overall, with that remaining source now
correctly named. Installed402 remains unchanged under the deployment hold.

The current remaining source selections are:

| Runtime | Remaining patch-site sources | Client scope |
| --- | --- | --- |
| libpong-ui18 | native_icon_scale18.c | Preferences |
| libpong-usb18 (historical name) | native_capabilities18.h | SpringBoard, Preferences, CommCenter, MobilePhone, callservicesd, MobileSMS, imagent |
| libpong-satellite-ui18 | native_satellite_ui18.c | Preferences |
| libpong-baseband-boot18 | baseband_boot18.c, baseband_context18.h, baseband_rfs18.h | CommCenter |
| libpong-ims18 | native_ims18.c, native_ims_events18.h, native_ims_server18.cpp, native_signal18.h, native_call_policy18.h | SpringBoard, Preferences, MobilePhone, callservicesd, MobileSMS, imagent, CommCenter |

Bounded searches of the selected UniXNU/Sheng and QcomBaseband sources found no
CoreRepair/Apple component-health producer to adopt. The original native optional
diagnostic contract is used at the previously allowed independent cellular service
boundary. No native return-NO patch is moved into XNU, and no original process
method is replaced by the new listener implementation.

All current migration source remains uncompiled by user instruction. This stage
uses native ABI/source reads, source/metadata parsing and whitespace/inventory
inspection only. It runs no compiler/linker/signing, tests, image verification,
device operation, installation or boot. Complete all remaining native cellular,
hardware and obsolete-path source work plus the full audit before building;
installation and boot still require later explicit user authorization.
