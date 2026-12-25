# Explicit native EndAll467

The independent service now preserves the original explicit EndAll variant.
The selected original CommCenter handler first checks kUuid, then kSource.
When both are absent, it dispatches the native EndAll controller. A supplied
source selects a different source-mode policy; a supplied UUID selects the
targeted control lane. The own parser now represents the reviewed no-UUID/
no-source variant as a separate EndAll operation. Malformed UUID/source
objects, custom disconnect causes and non-Normal source modes remain errors.
They never fall into EndAll. The original category6 and one-way transport
retain the same live phone/SPI or genuine boolean call grant.

The controller first requests an actual VOICE observation. After the real
card read, the shared management planner retains the complete actual live
ordinary cohort, including actual conference membership, IDs/lifetimes,
states, type, mode, direction and ALS. It requires one observed family/mode/
line for the selected bound modem subscription. Unknown/disconnecting,
emergency, mixed-family, unreviewed CDMA/NR/WLAN and other-policy cohorts
still require their complete native paths. A genuinely known empty list
does not manufacture a command ACK. Whole-plan/card rechecks, the actual
VOICE receive fence, owned UIM dependency and live exact-operation guard
run before the driver write. No automatic repeat or model-state write occurs.

Observed3GPP ordinary voice uses ManageCalls31/action8; observed LTE IP
voice uses ManageIPCalls4e/action5. The original selected GSM
createEndAllCallsReq formatter independently emits31/action8. Primary facts
come from the
[CS service-action enum](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/src/libqmi-glib/qmi-enums-voice.h),
[ManageCalls schema](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/data/qmi-service-voice.json)
and
[Gobi IP management declarations](https://chromium.googlesource.com/chromiumos/third_party/libqmi/+/master/gobi-api/GobiAPI_2013-07-31-1347/GobiConnectionMgmt/GobiConnectionMgmtAPIEnums.h).
CS and IP action values stay distinct. No implementation is copied or linked.

Actual ACK acceptance is separate from endAllEffectObserved. A later actual
post-ACK query must retain the same card/session and every former live call's
actual lifetime, explicitly show each ended, preserve its observed type/mode/
direction/ALS and show no live call. Ended conference membership may clear
in the real modem response. An optional actual IP response ID must belong
to the retained cohort before the effect is claimed. Missing rows, reused
IDs, changed sessions and failed reads remain unknown/error or an unobserved
effect. A fresh absence is never encoded as a fabricated native disconnect
cause or call history. Existing real status/cause producers remain responsible
for native events and peer invalidation on unobserved disappearance.

The original one-way request gets no invented reply port or hardware-success
field. It shares the conference cohort-controller path while keeping its own
exact operation guard and modem action. Actual failures remain errors; no
arbitrary targeted call row or no-call Dial classification is used for this
unscoped request. Full native EndAll failure-event policy, source-based
end-active/accept-waiting, end-held, emergency/mixed-family and broader call/
carrier/media behavior remain required. No combined old adapter is retired.

Source/ABI, Python AST, JSON/TOML, manifest/selection/retirement and whitespace
inspection only. Current source remains uncompiled/unlinked; the independent
service is unactivated. There are still24 components, three old injection
rules/eight patch-site files and no current migration build candidate. All798
deleted uninstalled products remain absent. No test, target function,
signature check, hash, compiler, linker, signing, phone operation, installation
or boot runs. Finish every migration source/obsolete-path audit before building;
installation and boot stay held for later explicit authorization.
