# Originating call identity and native keyboard keyplanes

## Device349 evidence

The user reproduced two outgoing call entries from one dial and persistent keyboard numeric-switch failure. Full native syslog and unfiltered CDC captures were retained locally for this reproduction. Mode8 now selected the original3GPP formatter, but native ORIGINATION still created a second STK/QXDM call while the initiating IMS call remained pending. Numeric physical metadata again contained callID1, IP type2 and states1/5/3. No speech or microphone success follows from modem CONVERSATION. Incoming-only classification repair did not cover the originating/dialed/media/active callbacks.

The original native CallInfo copy constructor retains its CFUUID at offset0, copies its owned strings and optional state; the corresponding destructor releases them. Native parsing places the real modem callID at offset92.350 records the real response's callID-to-initiating-UUID association, then copies subsequent physical callback CallInfo through those original constructors and restores that same owned UUID. The actual call ID, state, direction, type, technology and remote party fields remain unchanged. The mapping is bounded to eight calls per retained primary driver, revoked on driver replacement or teardown and retired on original end callbacks. No number/time heuristic, generated UUID, successful result or extra dial is used.

Primary DelegateBase may be a secondary C++ base. Ownership matching now resolves each exact native vtable's reviewed offset-to-top before comparing the retained delegate, instead of requiring equality between base and complete pointers. All originating callbacks, active/FWIM/held and end are covered. The identity mapping enables only after every required hook and the original copy/destructor checks succeed. The original null-delegate branch is relocated in each small forwarder trampoline.

## Native keyboard repair

The observed extended iPhone landscape PhonePad name fell back to a generic Complex-Pad_Default without a keyplane supporting type5. The scoped UIKit adapter asks the same22G100 factory for the baseline iPhone name with the extended Truffle variant removed, preserving orientation, language and screen traits. It uses that result only when the original lacks numeric support or valid keyplane-switch targets and the actual native replacement contains them. It does not invent a keyplane, emulate the123 key, change input modes or clear dictionaries. Normal complete layouts retain the original result. Traversal is bounded.

## Host and trial policy

Both nativearm64e libraries compile and sign with4096-byte pages. Device qualification remains separate. The kernel, matched ADT and working GPU are reused from348. Installation uses current on-demand APFS changed blocks; no full-system backup. Per the latest user instruction, all UI/call testing is manual and only startup logs are captured automatically. No taps, swipes, app launches or calls are issued. Panic-only REC remains enabled, ordinary reboot timers disabled.

## Installation

The on-demand update completed with593920 changed OS bytes and222MiB of required reads. Data/SystemOS were preserved and no full-system backup or readback comparison was performed. The unchanged348 image completed temporary Fastboot Sending2.684s / Booting5.532s. Native startup and runtime hook results are recorded after observation; no interactive trial runs automatically.
