# Native TU consumer restoration487

This round remains on libpong-ims18. Four class-method overrides of original
TUCallCapabilities are removed, restoring the existing original native consumer
implementations. The deleted native_call_policy18.h forced support from a
PongTransport owner string and replaced enabled/available computation with
kernel-display IMS/configuration properties. Transport ownership is not a
complete native client/sender-identity capability decision.

The original supportsTelephonyCalls implementation evaluates native
telephonyCallSupport greater than1, retaining its existing direct/relay policy.
Original supportsVoLTECalling and isVoLTECallingEnabled obtain their values
from the native senderIdentityCapabilities collection. Original
isVoLTECallingCurrentlyAvailable evaluates that collection with its original
native predicate. These are existing native implementations, not new service
models, copied method bodies or boolean replacements in another address space.

The source header is deleted. Its include, deferred installer and per-image
TelephonyUtilities activation path are removed from native_ims18.c. The old
four-method replacement loop, saved original IMP array, provider-owner gate,
property-only availability rule, library UUID match and console messages are
therefore absent from future source. The source manifest and current tracked
IMS source list remove the header. No replacement TU hook, interposition or
kernel policy shim is introduced. The original native library remains the
implementation of these four class methods.

This is a partial restoration inside the same IMS item. CoreTelephony query/
event substitutions and native server code patches are still selected. Their
outputs can still affect inputs consumed by TU. Restoring the four class
methods does not prove complete physical carrier/call/media integration or
unmodified behavior throughout that graph. Full six-field query/notification,
actual carrier/emergency/configured-data and sender/client inputs, complete
call handling and coherent service ownership remain requirements before the
whole library and bootstrap rule can retire. The whole-item retirement gate
is retained; this change removes a completed original-consumer override subset.

There was no separate TU runtime file or launch job: the removed code was
compiled into libpong-ims18. That shared runtime name remains selected for its
other incomplete modifications and must not yet enter RETIRED_RUNTIME_NAMES.
The installed historical library is unchanged. Its old TU overrides disappear
only when a later explicitly authorized full source build/update replaces or
retires the shared library. No incremental update, installation or boot occurs.
Kernel IMS display properties still have remaining client consumers and are
not falsely declared orphaned by this subset removal.

The focused audit inventories the remaining five native-client replacement
targets separately from these four restored TU methods. The full source audit
checks the deleted header, every retired symbol and active source/build/
bootstrap/package/runtime reference, current manifest membership, original TU
consumer ABI evidence and all other remaining patch sites. Private original
ABI dumps remain local. No native getter or target function is executed.

There are26 own components,665 manifest paths, three injection rules and seven
remaining patch-site files. The current IMS item has three patch-bearing source
files. No bootstrap rule is retired and the full objective remains incomplete.
All798 deleted uninstalled products remain absent and there is no migration
candidate. Source remains uncompiled/unlinked; the independent service is
unactivated. Only source/ABI, AST/JSON/TOML, reference/manifest and whitespace
inspection runs. No tests, compiler/linker/signing, target/signature/hash
execution, phone operation, installation or boot runs. Finish all migration
and obsolete paths before building; installation/boot still need later explicit
authorization. The two explicitly requested Sheng native file-page corrections
remain separately documented.
