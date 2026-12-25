# Native Angel layout and cellular capability contracts

Source migration and host compilation only. No installation, boot, Data
write, UI automation or image verification was performed. The installation
receipt remains services402 with no pending update. Six bootstrap injection
rules remain; the overall migration is incomplete.

## Native service classification

The original selected22G100 Version7 service cache stores Angel jobs under
`/System/Library/LaunchAngels/`, inside its `LaunchDaemons` dictionary. The
previous generator flattened these paths into `LaunchDaemons`. This changed
the native service classification that RunningBoard uses for PosterBoard's
memory policy. An injected `RBSProcessIdentity` view then supplied an Angel
type during the jetsam policy lookup.

The generator now preserves each source directory in both the canonical
plist path and cache key. Initial preparation, job updates and ownership
handling retain both directories. The eventual on-demand updater uses
`native_launch_layout18.py` to move previously flattened jobs, preserving
their existing fields and rejecting conflicting cache/file definitions.
It obtains the Angel list from the selected native source or the original
staged `stock-config/LaunchAngels` directory. No update was run here.

The complete PosterBoard identity-view class and RunningBoard method
replacement were deleted. `runningboardd` was removed from the bootstrap
client list. Unused historical compile-time UI injection lists were also
removed. The generated configuration selects581 jobs, including25 Angels
at their native paths. No native process identity or executable is changed
by this replacement.

## Native cellular capability discovery

The selected original MobileGestalt descriptor/read paths establish:

| Query | Original contract |
| --- | --- |
| `HasBaseband` | Traverse IODeviceTree for an actual `baseband` node |
| `cellular-data`, `contains-cellular-radio` | Derive from `HasBaseband` |
| `telephony` | Original phone/device-class policy plus `HasBaseband` |
| `CellularTelephonyCapability`, `sms` | Derive from original `telephony` |
| `BasebandChipset` | Enumerate `/product` keys and read `baseband-chipset` |
| `DeviceHasEmbeddedSIMOnlyBoard` | Read `/product/esim-only` |
| `CTGestaltHelper.hasBaseband` | Original cached `HasBaseband` query |

The kernel-selected ADT already contains the real Cape/X65 baseband node
and the selected native ABM software chipset property. It now explicitly
publishes `esim-only = 0` from Pong's physical-SIM configuration. This does
not report card presence, activation, registration or connectivity, and it
does not change the actual modem model, PAS owner or firmware.

Removed seven force-true typed cellular leaves, the embedded-SIM-only
trampoline, all generic cellular capability/ABM chipset answer overrides,
the `MGGetBoolAnswer` interpose and executable-entry replacement, and the
`CTGestaltHelper.hasBaseband` method replacement. Eight obsolete capability
aliases were retired. Unknown native answers remain native. The dyld image
callback still observes later PDP images rather than stopping after the
remaining MobileGestalt copy entry is installed.

Modem firmware/number answer substitution, satellite policy, PDP client
guards/lifetime handling, phone-number presentation, cellular-health policy,
baseband boot/context rewriting and IMS/client/call-model adapters remain.
No firmware, number, IMS, call or audio success is inferred from this work.

## Host results and remaining work

The latest native initializer, UI library and remaining modem library
compile with the selected arm64e iOS SDK. The ADT generator produced the
updated configuration with eight CPUs and12GiB memory, using the requested
skip-image-verification mode. Changed Python sources parse; the selected
source manifest has no missing paths. No test suite or device image check
was run. An intermediate modem compilation caught a stale removed-symbol
reference; the corrected source compiles in the final log.

The kernel binary remains the compiled407 kernel: this stage changes native
configuration and removes process modifications without adding a kernel
code patch. The new ADT is a configuration artifact, not a boot image.

Local receipts: `logs/pong/services408/runtime-build-final.log`,
`adt-build.log`, and `source-injection-inventory.json`; generated jobs and
compile command records are under `build/services408`. Private original
ABI inspection output stays outside the public source manifest.

Native status-provider selection, PosterBoard resource/protection/cache/
icon paths, keyboard resources, and the remaining cellular/IMS interfaces
still need replacements. Standard Sheng HAL/Metal frontend boundaries and
the separately documented Sheng native-text corrections remain distinct.
Host compilation does not qualify any device behavior.
