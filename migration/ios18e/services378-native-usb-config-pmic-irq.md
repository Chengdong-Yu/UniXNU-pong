# Native USB configuration and physical PMIC keys378

Actual377 reached the native USB controller, acknowledged bus transitions,
received480Mbps connection events and handled host SetAddress requests.
Mac IOUSBHost logs show18-byte descriptor transfers return success but a
zero descriptor type, followed by enumeration failure. No USB pairing was
established; no SMMU fault was recorded. The user returned the phone to REC.
The observed REC flag is not evidence of automatic recovery.377 has no USB
failure recovery function or parameter.

378 restores the matching original USBDeviceConfiguration configd plugin
and explicitly runs native configd as root/wheel in the imported mobile
launch domain. The original native daemon code, plugin signature and
MachServices remain native. This fixes a missing privileged configuration
boundary; it does not replace native descriptors with a custom USB stack.
The board now waits for a successful native USBDeviceCommand=SetDeviceDescription before requesting goOnBus, preserving the original gated setter and its result. The previous direct bus request could precede this native initialization. Unknown description/session state remains a prerequisite failure, never an empty descriptor or reboot. Actual descriptor transfer and pairing remain subject to device logs.
Old usb-mux executable, launch job and cached job entry must be absent before
this candidate boots. The old native_input18/touch and custom USB protocol
sources/build/injection paths remain deleted; remaining unrelated identity
adapters are separately tracked and are not claimed removed.

377 did not record the successful physical-key IRQ arming line.378 follows
Sheng's bounded whole-peripheral-configuration retry and PDC-version-specific
enable handling, retaining Pong SPMI/PON/GPIO addresses and ownership checks.
Fallback sampling is2ms instead of16ms, with no second software debounce.
The existing owned IOHIDDevice reports remain the only input route. Native
Power behavior still requires the user's actual observations.

Host kernel build, fresh closure, namespace install and device outcomes are
recorded separately. No backup, Data reset, UI simulation or USB-failure
reboot is authorized. Genuine panic-to-REC remains enabled.
