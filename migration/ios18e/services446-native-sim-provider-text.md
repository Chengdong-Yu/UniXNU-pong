# Actual SIM provider text446

The independent UIM producer now reads the selected SIM/USIM's actual service
provider name as a carrier-policy input. Original native operator-name requests
have distinct ordinary, localized and abbreviated modes, all produced by the
native naming policy. A raw SPN alone cannot replace those results. This stage
adds no guessed native SPN request or operator-name response and retires no old
call adapter.

EF_SPN6f46 must have its actual17-byte transparent extent. Its first byte supplies
the two display-condition bits and the remaining16bytes supply text. Actual
USIM service19 availability or SIM service17 allocation and activation admit the
read. These facts follow
[ETSI TS31.102 section4.2.12](https://www.etsi.org/deliver/etsi_ts/131100_131199/131102/18.06.02_60/ts_131102v180602p.pdf)
and [ETSI TS51.011 sections10.3.11 and11.5.9](https://www.etsi.org/deliver/etsi_ts/151000_151099/151011/04.07.00_60/ts_151011v040700p.pdf).
Unavailable services return an error before the file request; missing or failed
observations remain unknown. An actual empty text field stays empty, without a
generated operator label.

The own file codec and operation now use an exact three-file enum for GID1,
GID2 and SPN. It replaces the prior GID-only internal codec and lifecycle, while
preserving the existing native GID query result types and identity grants.
Every file retains its actual extent and payload checks, actual service-table
observation before and after, matching complete table bytes/application, a new
final CardStatus command, operation/card/application/channel revocation and
45-second freshness from the oldest table or file observation. SPN also checks
age after text conversion. All identity, home-network and carrier-file waiters
share the same16-total budget; at most one operation per file kind coalesces.
No arbitrary-file API, startup read, application selection, unlock, SIM write,
radio retry or reset is introduced.

Text structure follows the alpha-field rules in
[ETSI TS102221 AnnexA](https://www.etsi.org/deliver/etsi_ts/102200_102299/102221/18.02.00_60/ts_102221v180200p.pdf).
The owned framing parser accepts GSM default text and all80/81/82UCS2 forms. It
checks lengths, padding, escape boundaries and scalar range. Compressed ff
inside the declared content remains data. Compressed Unicode offsets are
expanded into canonical UCS2 units; complete GSM runs retain escape state.
No replacement GSM or Unicode character table is added.

Character conversion uses the original exported decodeString function from the
selected libCommCenterBase image, loaded only into this own service. Source
inspection establishes its two native libc++ string-reference parameters and
void return. The implementation pins22G100, checks the symbol's owning module
and retains the library; a missing or incompatible API returns an error. It
does not call an image offset, patch an image, replace a method or alter another
process. Canonical bounded segments keep character conversion within the
reviewed native decoder modes. Output must be valid UTF8 and at most64bytes.
The native C++ ABI and actual text behavior still require the eventual build
and device qualification; no native function was executed during this stage.

The upstream QcomBaseband source was consulted at its selected local input. It
confirms the role of actual ICCID/IMSI/GID in native carrier matching. Its
constant activation/acceptance and carrier-file acknowledgement bridge is not
copied as evidence of actual provisioning or modem configuration. Complete
carrier/MVNO qualification, native merge and signed override handling, SPDI/PNN/
OPL/display policy, emergency APN, sender personalities and six-field native call
capabilities remain unfinished. SPN data stays transient within the read; no
value log, persistent cache, broad snapshot or native notification is added.

The future builder source inventory adds NativeSimText, for21components; the
builder is not run. Current source remains uncompiled and unlinked under the
user's source-first instruction. Only native ABI/source inspection, Python AST,
JSON/TOML, selection/retirement and whitespace checks run. Three old injection
rules and eight files with patch sites remain. All798 deleted uninstalled
products stay absent. Finish the complete migration and full obsolete-path
audit before building; installation and boot remain held until later explicit
authorization.
