# Actual UIM application context468

The independent UIM producer now retains the actual selected physical card's
complete application observations and the four raw provisioning indices.
Previously it validated all application record extents but kept only the
primary GW application's type, state and AID. The actual native carrier
Multimode context distinguishes ordinary SIM identity from a1x card's GW
identity. A modem radio list or software model cannot establish that route.
This stage supplies the real card context required by that continuing work;
it does not select or claim a complete Multimode overlay.

The existing actual CardStatus query/indication remains the only input.
All four GW/1x primary/secondary indices are validated against the fully
parsed card/application array, preserving the actual ffff unassigned value.
For the explicitly selected physical card, each application keeps its actual
type/state, AID, personalization fields, PIN observations and UPIN replacement
flag. The card's actual UPIN observation is also retained. These are read-only
observations, not a guessed unlocked state or SIM operation. A physically
omitted slot keeps its application list unknown; an actually present empty
record has a known empty list. READY still requires the actual primary GW
SIM/USIM application in state7, now also consistent with the retained record.

The bounded own decoder follows the primary
[UIM CardStatus schema](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/data/qmi-service-uim.json)
and
[application/session declarations](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/src/libqmi-glib/qmi-enums-uim.h).
Existing bounds remain eight cards, sixteen applications per card and32 AID
bytes per application. All records are parsed before publication; invalid
secondary provisioning references cannot hide behind a valid primary GW
index. Exact TLV/record extents, actual transport receipt/channel evidence
and allocation failures are checked. Decode failures preserve an own errno
NSError, including ENOMEM, through the session and reviewed legacy POSIX
conversion. No implementation is copied or linked.

Selected-card application, security-state or relevant provisioning changes
advance the existing observation generation and revoke pending private reads
and dependent sessions. A foreign card's unrelated non-GW mapping change
does not invent a change of this selected application's identity. Raw indices
retain their actual original observation timestamp; they do not claim a
complete multi-slot/personality implementation.

The coherent private carrier input now retains the actual card observation
from before its EF reads and confirms the selected context throughout and
afterwards. Its oldest timestamp includes that card observation rather than
being renewed by later file work. Alias/MVNO matching validates the same
physical card, READY application, service-table application type and oldest
receipt. The new allocation/copy path also reports actual allocation failure.
Application AIDs, PIN observations and full private matching identities are
not added to native IPC, logs, caches or persistent records.

No unlock, PIN attempt, application selection, SIM write, modem reset, native
personality or carrier capability is fabricated. Ordinary/1x GW identity,
Multimode eligibility/scoring, GSMA/global/default/country layers, actual
emergency APN/personality and six-field native call capability consumers
remain required, alongside the remaining service/hardware migration.

Only source/ABI, Python AST, JSON/TOML, manifest/selection/retirement and
whitespace inspection run. Current source remains uncompiled/unlinked and
the independent service unactivated. There are still24 components, three
old injection rules/eight patch-site files, and no current build candidate.
All798 deleted uninstalled products remain absent. No test, native target
function, signature check, hash, compiler, linker, signing, phone operation,
installation or boot runs. Finish the full source migration and obsolete-path
audit before building; retain the installation/boot hold for later authorization.
