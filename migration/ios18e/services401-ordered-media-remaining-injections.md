#401 ordered native media and remaining injection inventory

## Actual400 early stop

The actual retained console stops before launchd: OS APFS checkpoint1551 is
read, but the expected root IOMedia does not bind. USB board PHY and SID
mapping complete; its native worker subsequently reports prerequisites
unavailable. No AFC process or userspace injection is executing at this
point.400 therefore does not qualify the new native AFC lease migration.
The same early stop occurred396;397/398/399 successful boots did not prove
repeated-boot reliability. Keep real native root deadline and panic handling.

401 replaces the Pong-only root-first/deferred-auxiliary publication path
with the owner-retained ordered publication used by ShengUfs. The actual
SystemOS, Data and OS window devices publish in that order. Each window
keeps its own owner reference after start, and its bounded matching checks
the selected real volume UUID and registry ancestry. UUIDs come from the
same selected volume-layout used by the kernel mount paths. Native storage
I/O, real UFS completions, retained DMA, per-window bounce/partial-write
ownership and disjoint write bounds remain. A missing real volume stops the
publisher with exact-window evidence and leaves started devices alive; it
does not invent media, extend root deadlines or reset merely for missingUSB.
The old callback-driven auxiliary publisher is removed rather than retained
as a fallback. Actual boot result remains separate from this source change.

## Remaining userspace process changes

Current bootstrap has twelve conditional library selections through
kern.exec_inject. A selection requires an actual owned installed library;
this source inventory does not prove every process loaded it. They remain
unfinished migration and are not a compliant final native-client design.

| Library | Current purpose / consumers | Remaining replacement |
| --- | --- | --- |
| libpong-ui18 | SpringBoard/backboardd/container/Preferences/launch services | Native kernel contracts and original framework/resource integration |
| libpong-audio-codecs18 | Native audio/video codec consumers, browser/media apps | Proper registered codec boundary without per-process entry patches |
| libpong-keyboard18 | InputUI and selected apps | Correct native keyboard/resource/input path |
| libpong-usb18 | Selected MG identity/capability consumers, cellular apps | Actual native kernel/DT MG resources; standard USB itself is native |
| libpong-cellular-health18 | Preferences/repair services | Native applicable board capability path |
| libpong-baseband-boot18 | CommCenter | Native ABM/Sahara boot protocol or independent service |
| libpong-container18 | App/container/framework consumers | Native MCM/container/file-resource contracts |
| libpong-widget18 | Widget/media/files/browser services | Original Mach service/container contracts |
| libpong-wallpaper18 | AegirPoster | Correct original resource/Metal interface |
| libpong-fileprovider18 | LocalStorage/Photos provider | Native entitled MCM/document storage |
| libpong-island18 | SpringBoard | Native display/model resources |
| libpong-ims18 | Selected cellular/call/SMS services | Native protocol backend and permitted independent cellular service |

Actual source mechanisms include Objective-C implementation replacement,
selected native entry rewriting and dyld interposition. They are recorded as
remaining work, not disguised as native provider integration. The user's
independent cellular-service exception does not authorize retaining injected
changes as the final design. Each replacement must remove its superseded
source/build/bootstrap/runtime in the same deployed candidate.

The400 AFC path has already removed its source, build helper and bootstrap
selection and retires its installed library/redirects, but it still requires
actual post-root native AFC qualification. Standard Sheng-required HAL and
Metal frontend boundaries are distinct from these process injections.
No broad deletion of still-functional replacements or user Data is made.


## Final host packaging

Final source kernel compiles and fresh native closure has31 components with
0 unresolved imports. The last interrupted assembly had completed the
source kernel/prelink/ADT/FAT stages but not the outer boot-container write.
Its process handle and process were absent on continuation. Resume only the
unchanged production container-writing tail over the completed packed
payload, preserving the original matched ADT, manifest and namespace.
The401 boot image and build record then complete. No image hashes, device
readback, full filesystem capture or new board identity are generated.
Duplicate FAT/ramdisk packing files are retired only after that completion.
Current-OS update and actual boot qualification follow separately.
