# Actual subscriber group input444

Carrier resources include GID1/GID2 and ICCID-qualified aliases alongside simple
PLMN aliases. Choosing only the PLMN or a default bundle while those qualifiers
are unknown can select another subscriber's carrier policy. This stage supplies
actual group identifiers through the independent UIM producer and original native
queries. Complete carrier selection and native policy loading remain unfinished.

Only the selected SIM/USIM application's GID1 and GID2 files are addressable.
The file identifiers and transparent structure follow
[ETSI TS31.102 sections4.2.10–11](https://www.etsi.org/deliver/etsi_ts/131100_131199/131102/18.06.02_60/ts_131102v180602p.pdf).
The own protocol codec follows the public
[QMI UIM schema](https://github.com/linux-mobile-broadband/libqmi/blob/main/data/qmi-service-uim.json).
GetFileAttributes supplies the observed length; the operation rejects absent,
nontransparent, malformed, zero-length or oversized metadata, then reads exactly
that length, bounded to4096bytes. It does not rely on a zero-length read meaning
the whole file. Existing unique-TLV, payload-length, card-status and encryption
checks preserve actual failures.

The session confirms physical CardStatus before the operation, binds the actual
card/application and channel generations, reads attributes and data, confirms the
extent again, then submits a new CardStatus command after the file work. Changed
cards, applications, expired observations and stopped sessions revoke pending
work; delayed completions cannot finish another operation. Freshness uses the
oldest actual attribute observation with the existing45-second bound. A second
attribute read detects resizing; it does not claim that unrelated card content
cannot change later. One coalesced operation per group kind shares the16-total
callback budget with ICCID, IMSI and home-network work, including internal callbacks.

The original CTXPCMobileSubscriberGID1Request and GID2Request report category5.
The listener accepts only those exact original classes, retains the identity
grant at admission and completion, and validates their mapped native slot. The
handler returns the original CTXPCSimCommonResultResponse with NSString/NSError.
Inspection of the original subscriber producer, stored-file copy and hex encoder
establishes lowercase hex with two characters per byte. Leading zeroes and ff
bytes are preserved; no BCD interpretation, trimming or invented absent value is
introduced. Group values remain transient and are excluded from broad snapshots,
logs, error detail and persistent storage. No SIM selection, unlock, write, reset,
automatic startup read or arbitrary-file request is added.

The selected CarrierBundleUtilities image supplies resource-reading helpers;
this investigation did not find a complete ready-made carrier-selection service.
No bundle or signed override has been selected, executed or verified. Actual
MVNO qualification, SPN, native configuration, emergency APN, sender personality
and the full six-field native call-capability producer remain in scope. The old
call-controller adapter therefore remains: three injection rules and eight source
files with patch sites. This stage retires no additional old rule.

Current source remains uncompiled. Metadata, source-selection, Python AST,
JSON/TOML and whitespace inspection run without a compiler, linker, signing,
tests, image verification or device operation. All798 previously deleted uninstalled
build products remain absent; there is no current migration build candidate.
Finish the entire remaining source migration and obsolete-path audit before
building. Installation and boot remain held until later explicit authorization.
