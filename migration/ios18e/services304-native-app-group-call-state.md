# Native application group recovery and call-capability investigation

Target: Pong, native22G100 iPhone17,2 / Darwin24 / arm64e.

Cleanup retired132superseded boot/kernel/map/OS-source output directories and two old host Data images, freeing11.14GiB. Current services300boot,302runtime,303compiled candidate,174native ABI/compiler inputs and installation receipts were retained. No phone Data, recordings or source checkout was removed.

Actual voicememod reports at22:47:56,22:48:06 and22:48:16 show repeated SIGABRT in NSSQLCore initialization. The original22G100 code raises when the SQL store has a nil or non-file URL. RCRecordingsDirectoryURL caches NSFileManager's group.com.apple.VoiceMemos.shared container URL and appends Recordings; the daemon's actual signed entitlement includes that exact group. The existing entitled native-MCM URL recovery was restricted to WebKit, and these consumers were omitted from the adapter selection.

The same recovery is now selected for VoiceMemos/voicememod and native Phone/Messages consumers. Successful original paths remain authoritative. Fallback requires the actual process entitlement, native MCM allocation/identity, a canonical existing AppGroup directory and matching caller UID; it never invents a UUID, bypasses container authority or substitutes an unrelated database. Native CoreData exceptions and errors remain intact.

Phone calls still end before an observed modem Dial request. Physical IMS registration/service availability remains real, while TU's cached VoLTE support/availability is false. A one-shot read now queries the original CoreTelephony call/system-capability APIs underneath TU, recording only booleans and validated dictionary key names. No number, message, account content or capability result is manufactured; these reads are used to locate the missing native state path.

Host: the new bootstrap, container adapter and native IMS library compiled. The OS update wrote626688actual changed bytes after222MiB of on-demand reads, with no full-system backup. Services304 uses the exact services300kernel/ADT to isolate this runtime change. Device outcomes are recorded after actual observation.

Device304: the user confirmed both VoiceMemos and Messages enter their main interfaces. The actual daemon log reports entitled group-container URL recovery through native MCM. CoreTelephony's original getCallCapabilities query succeeds but returns primary VoLTE availability0 while physical IMS registration/voice service subsequently remain2/2. Its system-capability dictionary exposes normal SIM/LTE/call-waiting capabilities. This separates the missing native availability bridge from radio registration and from the resolved app launch failure. Native calls and SMS delivery remain unqualified.
