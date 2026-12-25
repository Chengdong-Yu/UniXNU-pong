# Physical IMS voice availability in the native call model

Target: native22G100 / Darwin24 / arm64e, Pong SM8475/X65.

Services304 established that the original CoreTelephony getCallCapabilities query returns success with isVoLTECallingAvailable=false, even though the independent matched physical IMSA replies report registration2, voice service2 and voice-enabled1. This leaves another native state path inconsistent with the already bridged IMSRegistrationStatus model. The user also confirmed VoiceMemos and Messages open after the entitled native-MCM group recovery; those app-launch fixes are retained.

The native primary-subscription getCallCapabilities sync and async boundaries now copy the original CTCallCapabilities and map only its VoLTE availability from actual physical IMSA state. The exact22G100 class, getter/setter/copy ABI and CoreTelephony image identity are required. Both real SMP2P and QRTR must be online, repeated registration/voice reads must agree, and the state values must be recognized. Other subscriptions, unknown states, native errors, Wi-Fi/CS/emergency flags and original call operations are preserved. No global supportsVoLTE boolean, carrier provisioning, modem Dial response or message delivery result is replaced.

This is a state-translation repair, not proof of a completed call. Native TU cached support and native modem Dial/SMS transfer still need functional qualification after this deployment.

Host build completed. The update committed425984actual OS bytes after259MiB on-demand reads, retaining the exact services300kernel and the304app-group repair. No system backup or automatic reboot timer was introduced.
