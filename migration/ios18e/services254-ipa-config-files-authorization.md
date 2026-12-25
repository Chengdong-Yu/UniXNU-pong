# IPA host metadata and native Files authorization

Pong SM8475/X65 / iPhone17,2 iOS18.6.2 22G100 arm64e.
Follow https://unixnu.com/zh/porting/baseband and actual NothingOSS source
c402fcdb3a1523d10b15ef1123bced45456f7592. Preserve253's device-proven
physical command/SRAM/table initialization and full IPA handshake.

## Cellular

253 modem crashes at ipa_qmi_client.c:913 after its physical INIT_DRIVER
and uC exchange. The host handled only requests20/35 and rejected all
other messages. Adapt the actual native CONFIG27 callback, which accepts
metadata independently of starting MHI. Validate documented TLV shapes,
duplicates and ranges; retain a bounded actual copy. Match native24
filter-install notification acknowledgement as receipt of the actual
modem report, without claiming to install AP filtering hardware. Parse
its real16-bit status and mandatory bounded index list. Preserve original
35 completion notification semantics. Log the first32 actual host QMI
message IDs, sizes and results; no subscriber data. Other unsupported
operations remain errors. Actual radio, SIM, WDS and packet counters are
not synthesized. Physical mobile traffic still requires device evidence.

## Files

253's crash stack proves the new document_url adapter is loaded. Native
SecTask/AMFI deserialization and directory canonicalization can still
reject the actual group. Keep the native SecTask result first; only if
unavailable, decode this same process's actual kernel csops signed XML
blob with magic/length bounds. Never substitute entitlements from disk.
Read the original bundle Info only from the running extension path if
NSBundle fails. POSIX-resolve both the actual container and expected
AppGroup root; do not compare a Foundation-shortened /var URL against a
hard-coded /private/var prefix. Revalidate current UID, real MCM metadata,
entitlement, bundle ID and directory before restoring the native URL.
Bounded per-process state diagnostics retain the precise failing stage
without file names or entitlement contents. Original FileProvider IPC,
file authority, native metadata, music and all user directories remain.

Rebuild current kernel and adapter; refresh quiescent REC OS before
staging. Install only changed OS bands. Keep128GB Data, SystemOS, native
USB/Finder, WiFi, audio, Glyph, brightness, input and preferences. No
ordinary/panic reboot timer, rollback, PR/push, benchmark or image audit.

Actual254 outcome: Sending2.706s/Booting10.178s OKAY; native USB pairing,
validation/session and diagnostics all returned0. LocalStorage's private
runtime log confirms entitlement state3, container statef and restored1;
no new LocalStorage crash was captured across the four USB windows. Its
remaining media converter XPC errors are addressed by255. The physical
modem still exited before USB status capture. The expanded CONFIG schema
was incompletely parsed: native fields1a..1e were incorrectly rejected.
No working cellular IP traffic is claimed.
