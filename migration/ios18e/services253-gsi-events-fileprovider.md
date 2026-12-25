# GSI3.0 completion sources and native FileProvider access

Target: Pong SM8475/X65, iPhone17,2 iOS18.6.2/22G100 arm64e.

## Actual prior device evidence

252 reads physical IMEI, MSISDN, ICCID and IMSI, and completes DPM/WDA
raw-IP/QMAP5 negotiation. It still has zero IPA command completions,
so the existing complete WAN-ring/QMI/PDP chain is correctly gated off.
The actual command TRE is consumed but its event producer remains at
the initial address. No cellular IP traffic has been established.

LocalStorageFileProvider repeatedly aborts in the native
NSFileProviderManager documentStorageURL getter. The native bundle's
original document-group key and group entitlement are present. The
installed old adapter lacks the newer fallback and load diagnostics;
its per-phone validated group policy has not been staged. Copying the
music successfully to its actual group root did not repair this service.

## Repairs

Match the real NothingOSS GSI3.0 EE-local IRQ configuration even in the
polled owner: arm owned event sources, global error and non-debug general
sources, read back each requested setting, and consume owned EOB state.
Preserve native command-control acknowledgements, disjoint DMA ownership,
real event/descriptor/result validation and all uncertain-resource holds.
Do not interpret IRQ bits or a consumed TRE as a completed IPA command.
The full IPA5.1 SRAM, WAN rings, QMI and PDP implementation remains.

Resolve extension identity from the full executable basename, initialize
native provider/domain metadata before repairing the missing URL, and
return the actually validated URL without another lazy-cache overwrite.
Only the matching 22G100 extension, bundle ID and entitled group qualify.
The private root-owned group policy is derived from this phone's actual
MCM metadata and is checked again against on-device metadata and UID.
No guessed UUID, foreign sandbox path or fake provider is accepted.
Stage the new adapter and init explicitly; retain original extension
executables, native FileProvider protocol and the original Data MP3.

## Qualification

Host compilation and device evidence are recorded separately. Required
physical checkpoints remain real IPA command completion, INIT_DRIVER /
uC / INIT_COMPLETE, radio ONLINE, NAS registration and PS attachment,
WDS addressed session, actual WAN TX/RX. Files must enumerate and open
through the actual LocalStorage extension without the prior assertion.

Only changed OS bands are installed. Data128, SystemOS, native USB/Finder
pairing, WiFi, audio, charging sound, default ringtone, Glyph, keyboard,
brightness and user preferences are preserved. No automatic reboot,
rollback, PR/push, benchmark or image verification.

Host result: full current-source arm64e kernel compiled with returncode0;
27 native components have zero unresolved closure targets. The current
FileProvider adapter and init are rebuilt and explicitly staged together
with the actual three-group policy.40MiB /5 changed OS bands were committed;
Data and SystemOS preserved. Matching253boot-final is selected. Device
completion, Files opening and actual cellular traffic still require logs.

Actual253 device outcome: Fastboot Sending2.699s/Booting5.234s OKAY;
native USB returned. Pstore proves three real command completions, all
IPA SRAM/table phases, WAN rings, INIT_DRIVER acceptance and the actual
uC/INIT_COMPLETE handshake. The modem then aborts at ipa_qmi_client.c:913
on a failed QMI response; all services are removed. No mobile IP traffic
is claimed. Native LocalStorage still aborts. Its actual crash report
contains document_url in libpong-fileprovider18, proving injection works;
lack of stderr output did not prove an absent adapter.254 addresses the
remaining directory/entitlement rejection and host QMI requests.
