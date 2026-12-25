# Native subscriber query retirement416

Phone-number queries now retain the original CoreTelephony request/proxy,
subscription and error behavior. Original modem command drivers handle their
own DMS query and SIM/PBM record discovery, and the original SIM command-driver
MSISDN event path supplies subscriber updates. The existing native QMUX bridge
routes these real requests and replies on their actual client channels.

Delete native_cellular18.c and its build/manifest selection. This removes the
subscription getter, synchronous/asynchronous CT query and Settings formatter
replacements, as well as the diagnostic callback and delayed retry installer.
The old adapter treated an independent DMS value as proof of a read, present
SIM phone-number record and cleared native query errors. A real number string
alone does not establish those native record states. Original unavailable,
empty, unreadable and error results now remain authoritative.

Retire the kernel poll, callback, state and PongModemMSISDN registry property
whose sole remaining consumer was that adapter. The native clients' actual
DMS and SIM/PBM requests continue through QMUX unchanged. Native firmware,
equipment identity, SIM state, radio/IMS and data lifecycle paths remain their
own interfaces; no client object model is transplanted into XNU.

The full DEVELOPMENT arm64e kernel compiled with chained fixups and the current
Data UUID. The Settings-only UI library and initializer then compiled and
signed. The UI bootstrap rule now targets Preferences alone; its icon
scaling workaround remains pending. The complete protocol4 Metal bundle412
still matches the unchanged scanout interface. Five injection rules and eleven
source files with patch sites remain, so overall migration is incomplete.

Captured native logs establish a real DMS initialization refusal followed by
native MSISDN-file discovery; they do not prove the current source combination
returns a displayed phone number. Subscriber values are not printed or
synthesized. No SIM file, user Data, installation, boot or phone interaction
was performed. Native UI behavior remains device-unqualified during the hold.

To provide build space, only the two superseded, never-deployed409 standalone
kernel products were retired after the complete412 replacement already existed.
Sources, build records, runtime inputs and the actual401/402 deployment remain.
No test suite, benchmark, image verification, readback or full backup ran.
