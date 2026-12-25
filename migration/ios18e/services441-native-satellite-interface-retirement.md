# Native satellite interface and process-adapter retirement441

The original software-product feature table and actual satellite transport are
different inputs. The selected original getStewieSupport: handler looks up a
StewieInterface service. When that service is absent it returns no model and
NSPOSIXErrorDomain/ENOTSUP, rather than constructing a CTStewieSupport object with
invented status/hardware flags. The other reviewed Stewie handlers have the same
native missing-service error path. Bounded selected UniXNU/Sheng/QcomBaseband
source inspection found no satellite backend to adopt for the physical Pong port.

The independent listener now exports all15 original CTXPCServiceStewieInterface
methods with their original typed request/reply ABI and secure classes. Its
actual component inventory has no Stewie transport/backend, so each admitted
call completes with the original missing-service error. Queries return nil
models; mutations, blocking, orientation, codec, tryout and roadside operations
return errors without issuing hardware commands or supplying successful policy
changes. The test-command reply retains its unusual NSError-first ordering.
Original selector metadata assigns spi3 or category21 connection-assistant per
method. Both grant strings and category assignments were traced from the original
tables. Exact live peer/grant checks apply at admission and completion, within
the existing32-peer/8-request limits. Connection-assistant-only peers receive
only their reviewed methods and ping, with no implied private-cellular or identity
grant. No false support, registration, emergency/media or codec model is supplied.

The original Settings data-options path and subscription-context-menu path both
check canSetSatelliteCapability before asking the satellite subgroup for its
specifiers. The latter method contains the location authorization query that
the old UI patch skipped. Original capability-cache code handles an unsupported
query error before deriving its UI CanSet result. The service's scoped unsupported
capability query now applies native spi admission first and returns the native
unsupported error. The original cache and UI gates handle that error themselves;
no successful CanSet=false capability dictionary or permission answer is invented.
Both observed original paths therefore have their native availability gate again.
This source evidence is not device qualification of every satellite UI flow.

The six static satellite capability entry modifications and the two Settings
satellite entry modifications are deleted. native_capabilities18.h,
usb_compat18.c and native_satellite_ui18.c are gone. Both old bootstrap rules,
their compiler/stager functions, the satellite compatibility CLI/marker selection
and the preparer's old library copy are removed. Original native software-product
tables, CoreLocation authorization and Settings implementations run their stock
paths. The native USB controller/service configuration remains at its existing
kernel/native consumer interface; the historically named USB library contained
only satellite patches and is no longer selected.

The old libpong-usb18.dylib, libpong-satellite-ui18.dylib and pending-satellite-ui
marker are retired by the existing future REC/preparer paths. Stale runtime input
is rejected before REC target filesystem access; no updater or preparer ran in
this stage. Previously deployed402 and its rollback inputs remain untouched.
There is no current migration build artifact, and the798 previously deleted
uninstalled products remain absent.

Three process-injection rules and nine source files with patch sites remain:

| Runtime | Remaining patch-site sources | Client scope |
| --- | --- | --- |
| libpong-ui18 | native_icon_scale18.c | Preferences |
| libpong-baseband-boot18 | baseband_boot18.c, baseband_context18.h, baseband_rfs18.h | CommCenter |
| libpong-ims18 | native_ims18.c, native_ims_events18.h, native_ims_server18.cpp, native_signal18.h, native_call_policy18.h | SpringBoard, Preferences, MobilePhone, callservicesd, MobileSMS, imagent, CommCenter |

Full native call/carrier/emergency/multicall/audio/media, SMS/data, personality and
capability inputs, original client lifecycle/complete events, actual Apple2 Metal
features and remaining baseband/native interfaces remain unfinished. Coherent
service main/launch/native Mach-port/exclusive-QMUX ownership is still unselected;
this stage performs no partial service takeover. Separate unsupported native data
ports must be handled coherently at that final boundary. The two specifically
user-prioritized Sheng AW/MCM native file-page corrections remain transparent.

All current source remains uncompiled under the user's instruction to finish all
migration source and obsolete-path audit first. Only bounded native ABI/source
inspection, metadata parsing, whitespace and source-selection inventory run.
There is no compiler/linker/signing, tests, image verification, device operation,
installation or boot. Keep the deployment hold even after the eventual full
source audit and build until later explicit user authorization.
