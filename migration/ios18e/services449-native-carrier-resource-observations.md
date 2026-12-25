# Actual native carrier resource observations449

The independent resource reader now enumerates the actual native phone-profile
system and user stores and supplies their inventory to the coherent UIM alias
scorer. It obtains the directory constants from the original selected library,
and the user home URL from the original CoreFoundation lookup for the named
mobile account. It does not substitute the service's home directory, assume a
numeric UID or select a carrier from a host restore path. The phone folder is
the selected software profile's native resource family.

The reader records both stores and every directory/symlink inventory entry.
Actual ENOENT is allowed for the optional user store and is rechecked later;
other failures remain errors. The mandatory system store cannot become an empty
successful result on failure. Inventory retains original source indices and
directory origins. Scoring uses the actual coherent SIM input, with every
positive candidate retained, including duplicate aliases and equal scores.
Resolving an alias records its source origin separately from its bundle's
actual origin. A resolved target must remain within an observed native store.
There is no caller-provided filesystem root, silent candidate truncation or
default-bundle selection.

Original CTBundleUtilities uses the native unique-bundle creation API when
reading metadata. This component uses that same selected CoreFoundation API,
then reads identifier and version through
[CFBundleGetValueForInfoDictionaryKey](https://developer.apple.com/documentation/corefoundation/cfbundlegetvalueforinfodictionarykey(_:_:)).
That preserves the native key lookup, including localized values, instead of
substituting a direct dictionary parser or shared cached bundle object. A
missing or non-string field remains unknown; no identifier or version is
generated. Version comparison uses the actual original exported function,
whose reviewed implementation delegates to numeric CoreFoundation string
comparison. Missing-version and cookie preference remain separate native
policy and are not replaced with a version zero or directory bias.

The own reader retains directory handles while work is outstanding and records
actual device/inode, mode/owner/group, size and modification/change timestamps.
It checks alias, resolved bundle and Info.plist observations around metadata
reads, resolves aliases again, and rechecks directories/candidates before
completion. Metadata is obtained from a new native bundle object; no bundle
executable is loaded. A changed observation, failed read or invalid native API
aborts the result. The final callback checks the authoritative current UIM slot,
card/channel generations, READY and45-second source age again. Its resource
observation must also cross the final queue hop within one second.

The existing inventory bounds remain8192names and1MiB of names. Info.plist's
observed size is limited to1MiB, copied strings to4096bytes and result strings to
4MiB. A process-wide16-task limit retains outstanding native callbacks and
directory work until they end. Metadata bounds and before/after checks describe
observations; they do not make a concurrently changing native filesystem or
localized bundle content atomic. Full resource monitoring, cookie/eligibility
policy, signature validation and trusted overlay loading remain unfinished.
No observation or score authorizes a carrier configuration or hardware capability.

Full identifiers stay in the existing owned SIM/scoring read. The resource
result contains inventory records, metadata and provenance only, and is not
added to native IPC, notifications, value logs or persistent storage. No directory
is created, symlink changed, preference written or SIM/radio operation added.
The real version API and native resource primitives are called only by the
future own service; no target function is executed during this source stage.

The future builder inventory adds NativeCarrierResources, for23components, and
is not run. Current source is uncompiled and unlinked. Source/native ABI, Python
AST, JSON/TOML, selection/retirement and whitespace checks run only. Three old
injection rules and eight files with patch sites remain. All798 deleted
uninstalled products stay absent. Complete remaining migration source and the
full obsolete-path audit before building; installation and boot remain held for
later explicit authorization.
