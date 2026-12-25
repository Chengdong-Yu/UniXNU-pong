# 377 native USB lifecycle and physical key edges

Target: Pong SM8475, native22G100 arm64e/4KiB; software identity D84AP.

## Actual375 failure

The retrieved375 pstore repeatedly reports actual PMIC cable1 and native power request8. This is kIOPMNotYetInitialized: the selected AppleUSBXDCI has no classic PM registration. The SID0/PHY prerequisite gate was crossed. No native USB enumeration or pairing was observed. The user manually returned the device to REC.

## Source changes

The selected22G100 native USB family invokes slot177 with a boolean. Its implementation calls the subclass POWER_ON/OFF and native controller initialization/stop routines, retaining actual failures in x20 and returning x20 through x0.377 derives this target and caller contract from the selected donor and executes it on the controller workloop. It does not reinterpret the newer Sheng classic PM state numbers as an interface supported by this donor. All273 inherited signed slots and the native packet/configuration/Mux ownership remain unchanged. Logs are emitted on actual cable/result changes. USB failure recovery code and its boot parameter were deleted per the latest user instruction. A failed optional USB worker returns without rebooting; genuine panic recovery remains enabled.

The key worker previously sampled hardware before clearing its latched interrupt and recorded its wake sequence after both operations. An edge in that interval could be cleared or included in the baseline without another sample.377 captures the sequence first, acknowledges old interrupts before reading real state, then checks the same sequence after arming sleep. PMIC hardware debounce owns the state; the extra two-sample software gate is removed following Sheng's actual-state reporting. The existing owned HID frame queue and native parser are retained. No synthetic key, userspace injection or wake action is added.

## Qualification

Standalone native USB archive compiled successfully. Full kernel, fresh native closure, candidate namespace install and device evidence are recorded separately below. No backup or Data reset is permitted. USB, intermittent Power behavior and other hardware migrations remain unqualified until actual results are observed.

## Start cellular kernel migration

Following the upstream layer split, physical modem boot, QMUX/QRTR and WAN
already belong to PongBaseband.377 adds an owned kernel VOICE call-list
state boundary independent of bounded diagnostic logging. Only indications
from a currently matched physical VOICE endpoint are parsed. The complete
count/7-byte record extent, duplicate IDs and SDU/TLV bounds are checked.
Modem states remain raw; no native UUID or connected state is invented.
The copy API serializes snapshots; registry notifications execute after
releasing the QMUX lock. Real service removal and transport loss revoke
validity. This is not a replacement for the remaining in-process IMS/call
adapters and does not qualify voice audio.

Native framework/Objective-C model code cannot simply execute in the
kernel. Functions needing native user services remain outside the kernel
at the documented boundary. Their replacement must use an independent
service and real APIs; no new injection or swizzling is authorized.

## Final host build and deployment

The final377 full kernel compiled successfully after removing the USB failure
recovery function. Fresh native closure contains31 components with0 unresolved
targets. The843-byte boot command retains panicREC1 and omits USB failure
recovery. The on-demand updater committed372736 OS bytes after252MiB of
functional reads; no backup or Data reset. Fastboot Sending2.697s and
Booting10.176s returned OKAY. Initial passive observation has not established
native USB enumeration or pairing; Power behavior and the new VOICE interface
have no new device qualification. No automated UI actions were issued.
