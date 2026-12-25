# Native identity, aperture resources and audio discovery

This is source and host compilation work. The user still holds installation
and boot, including after migration. The phone remains REC with services402
installed; no403–407 image or runtime has been installed. Six bootstrap
process-adapter rules remain, so the full migration is incomplete.

## Native identity and equipment contracts

The selected22G100 MobileGestalt image's original descriptor/read paths were
inspected without patching or executing that image:

| Question | Original source |
| --- | --- |
| ProductType / DeviceClass | `hw.product`, then the original product-class parser |
| HardwareModel | `hw.target` |
| MarketingProductName | `/product/product-name` in IODeviceTree |
| ModelNumber | Root `model-number` property |
| RegulatoryModelNumber | Root property-key enumeration and `regulatory-model-number` |
| RegionInfo | Original `IOPlatformExpertDevice` provider's `region-info` |
| IMEI | Original CT equipment query or name-matched `baseband` / `device-imei` |
| Battery state | Original power-source APIs / `IOPMPowerSource` properties |
| DiskUsage | Native `statfs/getattrlist` over `/` and `/private/var` |

The ADT now provides the missing selected-profile model/regulatory/region
properties. Existing `hw.product`, `hw.target` and product-name remain
authoritative. These fields describe the selected software profile; actual
Pong serials, X65 identity and hardware resources are not replaced with Apple
donor identities.

The kernel's AppleBaseband-class service now has the native service name
`baseband` and publishes `device-imei` only from a successfully matched
physical DMS GetIDs reply. The existing fifteen-digit/nonzero validation
remains. Linkdown revokes it; genuine value changes notify registry clients
outside the QMUX lock. The previous custom IMEI property name is retired.
This implements the native registry branch. The separate original CT/QMI
branch and current client behavior still require qualification; no equipment
information, activation or network result is manufactured.

Retired process code includes twelve typed static-identity trampolines,
static MG model/board/product/region answers, the typed IMEI trampolines,
battery answers, storage/int/dictionary replacements, and the entire Settings
identity/capacity/IMEI setter adapter. `native_identity18.c` is deleted from
source, compilation and the source manifest. Generated software serial-file
overrides and their stale runtime file are retired. Original capacity/free
space now describe the actual filesystems. Data is not resized or erased.

## Native D84 visual configuration

The original D84AP22G100 DeviceTree contains:

- `/product/island-notch-location`: u32 `144`;
- `/product/display-corner-radius`: rational words `55,1`.

The selected MobileGestalt Dynamic Island getter resolves the former through
the original device-tree/property-key reader. Both fields were missing from
the Pong generator. They are now selected with the D84 profile, while actual
panel pixels, timing and brightness hardware remain Pong-specific.

The forced MG/SBS visual-capability code patches, embedded-scene main-aperture
getter replacement and persistent black backing are deleted. The entire
`persistent_island18.m` library, build tuple, bootstrap rule, package selection
and installed-file path are retired. Native activity/scene lifecycle remains
in the original clients. This does not establish that every aperture/status
layout works; current status-provider patches remain explicitly unfinished.

backboardd no longer appears in any bootstrap injection target. The separate
remaining modem shim also drops its unused lockdownd constructor target.
Native USB transport, lockdownd and pairing are untouched by this source work.

## AudioServerPlugIn late provider discovery

The standard Sheng-style HAL previously attempted one native IOAudio2 open in
Initialize. If ADSP/Speaker publication arrived later, initialization failed
and the host had no arrival path. Its device list was also unconditional.

The HAL now registers a genuine IOKit first-match notification for the exact
native Speaker provider. A valid plugin may initialize with an empty device
list. The device UID, device list and owned objects remain absent until real
open, memory maps and a nonzero native timeline succeed. Once they do, a
release/acquire publication boundary precedes the original host's device-list
notification. No host callback runs under the connection lock; initial
enumeration updates the list without notifying a partially initialized host.
There is no readiness timer or synthetic audio completion.

An invalid timeline also unmaps both owned mappings before closing the failed
connection. Capture remains absent while the real kernel capture endpoint is
unqualified. Existing actual PCM/start/stop/control ownership and the native
route consumer remain. This is an allowed HAL implementation, not an injected
replacement of a native audio client. Its compilation does not prove playback.

## Cleanup, evidence and remaining work

Inactive old iPad fallback-provider, activation/setup, wallpaper catalog and
database-conversion branches are removed from the current native UI source.
Old cache UUIDs/entry offsets are no longer selected there. The remaining
native UI policies have not been relabelled as migrated.

Full arm64e kernel, static bootstrap, UI/modem libraries, remaining scoped
adapters, source ADT and the standard HAL compile. Source configuration reads
and selected original ABI/resource inspection are recorded locally under
services407. No device test, benchmark, image hash, backup, readback comparison,
update or boot was run.

Remaining rules are UI, keyboard, modem identity/capability/lifetime,
cellular-health, baseband-boot and IMS. Original-client modifications in those
rules still require genuine native interfaces or, where permitted, an
independent cellular service. Kernel `kern.exec_inject` is still selected.
The two explicit Sheng-style validated-page text corrections also remain
separate and transparently documented. Hardware Iris2 decoding, microphone,
receiver, voice media and native audible playback are not newly qualified.

Keep the deployment hold and REC state. Continue the remaining migrations,
then repeat the final source/build/bootstrap/package/kernel audit.
