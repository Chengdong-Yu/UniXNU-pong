# Native naming, physical key recheck and kernel DSO391

The full migration remains incomplete. The user reports silent speaker and
intermittent physical Power in390. Actual390 confirms a standard HAL native
client open and native host-clock handoff, but no playback StartIO. The
standard plugin preserves genuine property errors and records each rejected
interface property once in its own bounded lifecycle log. It does not modify
native client code, add a process hook or publish fake capture/PCM.

Power remains IRQ driven. Its missed-edge safety check was64ms, long enough
to miss an ordinary short press when the IRQ coalesces/is delayed.391 reduces
that check to8ms while keeping the original PMIC debounce and2ms no-IRQ
fallback. The storm detector previously counted every sampling iteration;
it now counts only actual IRQ arrival deltas. No press/wake is synthesized
and the pre3.2 PDC enable layout remains board-specific.

The Wi-Fi native naming user client previously logged every dictionary and
returned success unconditionally.391 follows the native IONetworkStack
register command/unit/entry-or-path protocol for this actual self-named en0.
Only its registered object/unit receives success; malformed/unknown requests
retain errors. The naming service is published after real ifnet attachment
and the IO80211 registry object. No user-space configd/wifid patch is added.
The remaining configuration helper is not removed before genuine native
completion is observed, and is not claimed fully migrated.

Actual390's next panic is on vm_allocation_sites_lock during native IOABP
mapping/accounting, with the owner in OSKext::kextForAddress.391 moves that
function's existing exact kernel_text_contains identity result before the
shared account search. The predicate covers only the source kernel's actual
TEXT/TEXT_EXEC/DATA_CONST ranges; retained kext ranges keep their original
lookup and accounting. This removes unnecessary lock acquisition for native
kernel logging. Lock algorithms, assertions, allocation tags and timeout
thresholds are not disabled. A successful compile is not proof that all
contention or the observed panic is fixed.

The native USB trust log also distinguishes phone-side Pair acceptance from
host failure fetching a protected optional WiFi address before session setup.
A private host helper follows standard upstream lockdown/usbmux pairing/TLS
and stores only genuine device-accepted host records; optional WiFi metadata
is fetched after the authenticated session. It does not patch the guest or
forge Apple activation/DRM/certificates. Private host credentials/helpers are
not public source inputs. Actual native pairing/service results remain device
qualification, as do audio, Power and Wi-Fi naming behavior.

No live APFS reads, full backups, Data wipe, automatic UI actions or USB-failure
reboot. Real panic-to-REC remains enabled.390's completed native power consumer
retirement remains selected and old code is absent before the next boot.

References: UniXNU USB/network/power/baseband porting guides; Sheng
ShengBattery.cpp, ButtonProbe.cpp, WifiNet.cpp; Apple IONetworkStack source
for the native registration command dictionary and selected11417 OSKext
source for exact source-kernel DSO identity.
