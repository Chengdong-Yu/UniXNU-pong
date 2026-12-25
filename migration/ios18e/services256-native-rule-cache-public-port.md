# Native IPA extended-rule reception and public native port

255 proves the complete CONFIG27 exchange succeeds. Its retained request
history identifies the next exact modem failure: request23,1592bytes,
fieldsb0, error94. MPSS then exits. This identifies the real missing host
rule-reception stage, rather than a SIM or firmware-loading failure.

The NothingOSS c402fcdb3a15 implementation separates
ipa3_copy_ul_filter_rule_to_ipa (validate/cache modem rules) and
ipa3_wwan_add_ul_flt_rule_to_ipa (install hardware later). Implement the
first actual stage for the native extended-rule wire format:150-byte
packed equations and173-byte records including their fixed arrays. Bound
all counts, flags, indices, routes and mux values; preserve a full real
request and all rule IDs. Build the response with those actual IDs after
committing the complete validated cache. Keep snapshots transactional,
revoke current rules on modem service removal and retain physical DMA
ownership. Do not send a fabricated FILTER_INSTALLED notification or
claim packet/classifier/NAT offloads that are absent. The actual QMAP
software-checksummed DMA path remains separately gated by hardware,
handshake, WDA and WDS state.

The public PR uses an isolated native source layer so current remote
scripts/workflows and driver submodule pins remain intact. Publish all
cumulative public hardware, kernel and generic runtime adaptations,
including WiFi, brightness, HID, USB, UFS, audio, power, GPU and baseband.
Exclude personal audio, customized default/charging-sound and media
import helpers. Preserve generic audio driver/decoder/ringtone recovery.
Native source materialization and compilation are recorded separately
from device cellular qualification. No automatic reboot timer or release
claim is added; real network registration and packet TXRX remain the
acceptance criteria.

Host result: current-source full arm64e kernel returncode0,27-component
native closure0unresolved; matching boot-final generated and40MiB changed
OS bands installed. Public source materialization succeeded; the sanitized
UI library/static init compiled. PR13 preserves existing scripts/workflows
and submodules and passed both remote porting-record checks. Device rule
reception, radio and IP traffic qualification remains separate.

Actual256 outcome: native USB and paired diagnostics return normally;
CONFIG27 accepted. Request23 now reaches the parser but is refused as
malformed; modem goes offline and no cellular IP traffic is observed.
PR13 was merged by the repository owner after both record checks passed.
Further local work in257 aligns reception with native opaque equation
storage and retains exact validation-stage summaries for remaining errors.
