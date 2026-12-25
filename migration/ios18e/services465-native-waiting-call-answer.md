# Native waiting-call answer465

The independent service now carries the original Normal Answer intent through
the actual waiting-call operation. The original controller distinguishes a
single incoming call from answering a waiting call while holding the active
call. The existing native request, UUID, Normal source mode and live phone/SPI
or genuine boolean call grant remain the frontend; no new endpoint or client
patch is added.

The own planner requires a fresh known VOICE list, its actual receive sequence
and the exact target ID/lifetime. A lone incoming MT ordinary call selects
Answer22 with its actual ID. One waiting MT call plus one active ordinary call
of the same actual type, mode and ALS selects hold-active/accept-waiting action3:
ManageCalls31 for observed GSM/UMTS/LTE voice, or ManageIPCalls4e for observed
LTE IP voice. The original selected GSM formatter was inspected for its
ManageCalls31/action3 output. Primary protocol facts independently distinguish
[waiting state7 from alerting state5](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/src/libqmi-glib/qmi-enums-voice.h)
and define the
[ManageCalls service-action field](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/data/qmi-service-voice.json).
No library implementation is copied or linked.

Duplicate IDs, missing lifetimes, extra live calls, another held call,
conference/emergency/nonordinary calls, mixed families/modes/lines and
unreviewed CDMA/NR/WLAN paths remain errors for this operation. They remain
part of the complete migration objective. Explicit end-active/end-held
answer behaviors remain distinct native intents; Normal Answer never turns
into either behavior.

The session retains and rechecks the entire plan after the real UIM read.
Its actual VOICE receive fence, owned UIM observation dependency and live
exact-operation grant are checked at the driver write. A newer frame revokes
queued admission. The prior single-call predicate has been removed and
replaced by this shared planner, including its original direct-answer lane.
There is no optimistic in-memory state change or automatic mutation retry.

The actual command identifier accompanies each own receipt. The native
controller admits management ACKs for waiting Answer without inventing the
mandatory response CallID used by direct Answer22. An optional IP management
CallID is still checked against the real target. Negative31/4e replies use
the independently validated existing management failure proof and targeted
ControlFailure6/public159 path; they cannot borrow the no-call Dial branch.

Actual ACK acceptance remains separate from answerEffectObserved. A new
post-command query must have a later actual receive sequence than the ACK,
the same card/session/target lifetimes and a fresh actual list. The target
must actually be active, its former active peer must actually be held, every
same-lifetime member must retain its observed family/mode/direction/ALS and
conference identity, and no extra live member may appear. Direct Answer
uses the same evidence path for its lone target. Missing or failed reads
remain unknown/error; an observed incomplete transition remains false.
The held-call effect path also now explicitly requires a post-ACK receive
sequence. None of these receipts claim working audio or media.

This source stage does not retire the combined old call adapter: full
end-other/conference/multicall/emergency/carrier/source/alternate/event/audio
policy, SMS/data, service ownership and remaining hardware migration are
still required. Three old injection rules/eight patch-site files remain.
Component count stays24. The independent service remains unactivated.

Only source/ABI, Python AST, JSON/TOML, manifest/selection/retirement and
whitespace inspection run. Current source remains uncompiled/unlinked. No
native target function, signature check, hash, test, compiler, linker,
signing, phone operation, installation or boot is executed. All798 deleted
uninstalled products remain absent; no current build candidate exists.
Finish the complete source migration and full obsolete-path audit before
building, and continue to hold installation/boot for later authorization.
