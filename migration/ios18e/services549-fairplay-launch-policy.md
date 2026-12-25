# FairPlay startup policy on Pong

s548 reproduced the original Lockdown wait after restoring the USB transport. At 105 seconds its Lockdown main thread was in the CESM startup path, waiting for a synchronous Mach reply to request 1203. The original 22G100 FairPlay job advertises `com.apple.fairplayd.versioned`. The native `appstored` and `locationd` clients still waited for `mobileactivationd`, and DataMigrator remained in the system app install group.

The opt-in `pong_disable_fairplay=1` development boot argument uses launchd's normal job override on Data. It sets `com.apple.fairplayd.H2` to disabled, preserving other boolean entries in the existing XML dictionary. Unexpected input is left in place and the kernel reports the error. The same development activation configuration and native USB personality are selected for the trial.

The host merge check exercised the empty, existing and unsupported policy formats. All 31 native components linked with no unresolved imports. The temporary s549 boot enumerated on the same physical USB port and the original Lockdown `QueryType` returned `com.apple.mobile.lockdown`. The same request timed out on s548. The unpaired `ActivationState` request returned `GetProhibited`, and the pre-clean-install pairing record was rejected with `InvalidHostID`.

The job override persists on Data. The next REC capture is needed to confirm that launchd consumed the override and to compare the current SpringBoard and DataMigrator waits.
