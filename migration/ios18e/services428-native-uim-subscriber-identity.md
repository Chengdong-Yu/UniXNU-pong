# Native UIM subscriber identity428

The independent service now implements the original SIM identity and mobile
subscriber identity requests using actual read-only UIM files. EF_ICCID is read
from the explicitly mapped physical card/MF session. EF_IMSI is read from the
actual selected READY SIM/USIM application's nonprovisioning session and real
AID, with its corresponding SIM or USIM path. Only these two reviewed files are
accepted. No application selection, unlock, SIM write or identifier generation
is introduced. The wire and slot/session mappings follow the primary
[libqmi UIM schema](https://github.com/linux-mobile-broadband/libqmi/blob/main/data/qmi-service-uim.json)
and [UIM enums](https://github.com/linux-mobile-broadband/libqmi/blob/main/src/libqmi-glib/qmi-enums-uim.h).

The parser checks complete unique TLVs, exact returned lengths, card status
words when present and plaintext results. ICCID decimal nibbles and trailing
padding are checked;18 through20 actual digits are preserved without appending
or replacing a check digit. IMSI decoding checks its encoded length, identity
type, odd/even marker, decimal digits and padding. The actual digits are kept;
no subscriber value is derived from a slot UUID, IMEI or software model. The
format interpretation was cross-checked against the selected UniXNU file reader
and primary [Osmocom pySim codecs](https://github.com/osmocom/pysim/blob/master/pySim/utils.py).

The UIM session bounds identity waiters at16 total across both kinds and
coalesces each kind into one in-flight read. It reads actual CardStatus before
the file operation and submits a new status command afterward. A confirmation
cannot borrow a status query already in flight before the file read; those
waiters wait for the next query under the existing16 total status-waiter bound.
Card/application changes, expiry, stop and connection generation changes revoke
bound operations. An old file reply cannot complete a newer identity request.
File errors preserve their actual cause and do not turn a card into READY.

The native request handlers construct the original
CTXPCSimCommonResultResponse with an actual NSString result. Both original
requests report entitlement category5, which the selected native table names
identity. The listener admits that exact live audit-token grant per request;
spi and public-signal-strength alone do not authorize an identity read. An
identity-only connection likewise receives no private subscription, signal or
IMS permissions. Identifier bytes are absent from logs, errors, general state
snapshots, notifications and persistent caches.

Original descriptor/request ABI inspection also establishes that telephone-domain
CTServiceDescriptor instances convert to original slot compatibility contexts
inside the native request constructor before transmission. Existing handlers
already accept the resulting reviewed context. This does not require another
descriptor decoder. Other domains, broader personality identity and public
subscription/context setup remain pending; a slot address is not a SIM identity.

All twelve components compile and the framework-linked arm64e library links and
signs. The builder opens no device. No listener/controller activation, main or
launch selection, native service-port handoff, installation, boot or device
operation ran. Five old injection rules and eleven source patch-site files
remain. Full personality/card lifecycle integration and the remaining native
and legacy cellular operations are still incomplete. No tests, benchmarks,
image verification/readback or full backup ran. Hardware/native client behavior
remains unqualified, the goal remains active and deployment remains held.
