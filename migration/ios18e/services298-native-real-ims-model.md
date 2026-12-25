# Native iOS model for physically registered IMS

Actual297 independent physical queries/indications prove IMSregistered2,
WWANtechnology1, voiceavailable2, SMSavailable2 and one real IMS PDP.
The original22G100 native CTIMSRegistrationStatus still returns both
registered booleans false with no query error. Do not confuse this
remaining native representation gap with failed carrier registration.

Create a small standalone exact-UUID-qualified native consumer adapter:
CoreTelephony UUID075772c9f3df3f2f8d53008eed17d8b5, actual synchronous
getIMSRegistrationStatus:error: and asynchronous completion forms. On
only primary slot1/telephony domain1 instance1, read current real
AppleBaseband IMSA provider properties. Only actual fully-registered2
and serviceavailable2 map to native registeredVoice/SMS true. Limited,
unregistered, missing/unknown or changing states remain distinct. Preserve
original native query errors and every other slot/domain. Instantiate the
original CTIMSRegistrationStatus class through verified setter ABIs, not
a fake carrier response or serialized payload substitute.

Inject this small model adapter into SpringBoard, Preferences, MobilePhone,
callservicesd and the bounded native reporter. Do not add UIKit or the large
UI adapter to a telephony daemon. Original CommCenter, modem, SIP auth,
PDP, voice/RTP/audio, user/call policies and credentials remain unchanged.
Explicit helper installation happens only after the qualified native image
is loaded; regular UI installation is scheduled outside the dyld callback.
Original subscriber values never appear in logs.

Reuse the297 kernel/ADT and all qualified physical registration/control,
codec identity, persistent island and brightness/volume repairs. Full goal
still requires microphone PCM/native input and receiver integration, and
actual call/audio qualification is not inferred from IMS registration.
No backup, Data reset, benchmark, PR/push or automatic reboot timer.
Host/deployment and actual native-model outcomes follow below.

## Actual native registration outcome

The current native APFS update committed647168 changed OS bytes after
218MiB of on-demand reads, without backing up/resetting the system or Data.
The exact297 image temporarily booted successfully. Native USB returned.

Actual independent modem status remains fully IMSregistered2, WWAN1,
voiceavailable2 and SMSavailable2, with one real IMS PDP and last_error0.
The native primary model now returns voice_registered1 and SMS_registered1,
query error0. This qualifies physical registration and native IMS state
integration; no credential or carrier response was synthesized. It does
not prove that iOS can place a call or exchange speech/RTP.

Persistent native idle backing reports2 windows visible2. WCD938x is
physically enumerated with the expected device ID on the actual v1.7 master.
Microphone PCM, native input publication and the system receiver route
remain incomplete and unqualified. The full user goal stays active.
The final device stays running, with no ordinary/panic reboot timers.
