# Selected native USB configurator and kernel VOICE owner379

Actual378 correctly used the physical PDC2.7 enable bank and armed SPI481
(real IRQ mode1). Intermittent Power behavior remains user-qualified only;
this is evidence that the previously skipped IRQ path now executes. USB
waited for an actual native description, but none was submitted. No reboot
was requested on USB failure. The user manually returned to REC.

The selected22G100 original IOUSBDeviceFamily contains the exact
Configuration-standardBringup personality: IOUSBDeviceConfigurator matched
to IOUSBDeviceController/ConfigurationType=standardBringup, with the native
AppleUSBMux interface.379 checks that complete declaration against the
original kernel input, registers that native personality and selects its
configuration type in both the provider configuration-string and controller property. Native code allocates and validates descriptions,
interfaces, requests and endpoints. There is no custom descriptor array,
userspace USB daemon, fake transfer completion or old transport fallback.
Original configd remains at its upstream boundary. The original configurator calls native createUSBDevice directly rather
than the userspace command. The board observes its real first on-bus
transition under the native workloop gate, then retains that initialized
description lifetime for subsequent physical cable changes. The selected
on-bus field is derived from the same checked native goOnBus body. An
unknown initial description never authorizes forcing the bus on.

The new independent kernel VOICE owner uses its own QRTR client0x154,
requests only public call-notification registration and GetAllCallInfo,
and consumes matched responses/indications. It never dials, answers,
hangs up, sends SMS, changes a subscription or reads numbers into the
published state. Endpoint/transaction/message/result and TLV bounds are
checked. An indication after a query supersedes that query's snapshot.
Service/link loss and failed state queries revoke that owner's cached
validity instead of manufacturing call termination. Native process state
adapters are not replaced by this observer yet: UUID/model policy and
real voice audio still need their separate native/service interfaces.

No backup, Data reset, automatic UI action or USB-failure reboot. Genuine
panic-to-REC remains enabled. Build and actual device results follow below.
