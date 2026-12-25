# Actual native carrier alias scores448

The own carrier matching component now consumes the coherent UIM input through
readCarrierAliasScores. It implements the reviewed ordinary SIM-info candidate
parser and scoring from the selected22G100 native producer. Original lookup
uses the complete IMSI value in this route; it does not replace that value with
a guessed PLMN prefix. CarrierID and HomeBundleIdentifier have separate original
routes and remain pending their actual producers and resource-policy integration.

Alias fields use the observed underscore separator and GID1-, GID2- and ID-
qualifiers. The first recognized qualifier is retained, matching the original
dictionary-add behavior; unknown fragments do not become new conditions in this
schema. Native matching is case-insensitive for these digit/hex fields. A valid
IMSI prefix supplies50 plus9times its matched fraction of the full actual IMSI.
Each qualified GID supplies15 plus4times its matched fraction of the full actual
GID hex value. An ICCID qualifier supplies10 when its prefix matches. Any supplied
qualifier that cannot match actual evidence rejects that candidate. Optional
service unavailability cannot be replaced by invented GID data.

The full input is checked before and after scoring: actual slot and card/channel
generations, identifier kinds and digits, EF_AD-qualified home prefix, exact table
permissions and matching optional-field presence, bounded group/provider values,
valid provider text and oldest-source timestamp. Every retained observation must
be fresh and bound to the same card/channel; the top timestamp must equal the
oldest supplied field. Missing or contradictory evidence remains an error. The
score does not create an activation CarrierID, subscriber UUID, display label,
provisioning state or positive hardware capability.

Floating-point arithmetic keeps the reviewed separate fraction, multiply and add
operations. FP contraction is disabled using the supported
[Clang floating-point pragma](https://clang.llvm.org/docs/LanguageExtensions.html#extensions-to-specify-floating-point-flags).
No compiler or target function is run during this stage. Native behavior and
numeric qualification still require the eventual full-source build and device
work; source inspection alone does not establish them.

The result retains every positive match in the supplied inventory's order, with
its original source index and card provenance. Equal scores and duplicate aliases
remain distinct. Original candidate preference also considers bundle versions,
cookies and other resource state; this component does not invent a tie-breaker
or select the final bundle. Actual resource inventory/provenance, version/cookie
policy, CarrierID/HomeBundleIdentifier handling, overlay/signature loading and
emergency/personality/native call-capability consumers remain unfinished.

Scoring runs off the UIM queue on one own worker queue. A process-wide16-read
limit includes actual in-flight callbacks until their retained work ends.
Inventory is bounded to8192names,255bytes each and1MiB total. Oversized inventories
fail as a whole rather than silently dropping candidates. The final callback
checks the authoritative current UIM slot, card/channel generation, READY and
freshness again. Full identifiers leave with the worker's input; scored output
contains inventory records and provenance only. No native wire class, endpoint,
notification, value log, persistent cache, SIM mutation or startup read is added.

The future builder inventory adds NativeCarrierMatch, for22components, and is not
executed. Current source is uncompiled and unlinked. Only source/native ABI,
Python AST, JSON/TOML, selection/retirement and whitespace inspection run. Three
old injection rules and eight source files with patch sites remain. All798 deleted
uninstalled products remain absent. Full migration and obsolete-path audit must
finish before building; installation and boot remain held for later explicit
authorization.
