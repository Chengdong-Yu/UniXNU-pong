# Native USB configuration on 22G100

The s547 REC capture contained successful snapshots at 105 and 850 seconds. At both times, DataMigrator was waiting for the system application migration wrapper to finish its install group. `appstored` and `locationd` also waited for `com.apple.mobileactivationd`. The activation daemon continued to abort at the previously identified Lockdown initialization call site with the development activation profile enabled.

The intact copy of the s547 `lockdownd` stack in the kernel console resolves to a synchronous Mach message during `create_cesm_context`. The original request has ID 1203. Earlier UniXNU device records identify that request in a related FairPlay wait. The receiving service and its result require confirmation on Pong.

s548 selects the original `Configuration-standardBringup` personality from the 22G100 `IOUSBDeviceFamily` collection. The build checks that its controller match and `AppleUSBMux` configuration match the donor. The four development activation properties remain enabled. The current OS, SystemOS, and Data volumes are reused.

The full kernel and native component closure built successfully. After a temporary Fastboot boot, the Mac saw the original USB device and its configuration. USBMux opened port 62078, but the original `QueryType` request timed out. A paired Lockdown session, `syslog_relay`, activation, migration completion, and the native interface still require verification.
