# Native IP voice state recognition

345 reached the physical QMI VOICE Dial20 endpoint and the real modem returned call ID1. It then emitted AllCallStatus2e indications. The original native driver reported unknown/invalid CallTechnology, ignored indications and left the UI at Calling. A modem call ID alone is not a connected call.

The exact22G100 native VoiceStatus implementation (MCommandDrivers image UUID6f90175771e43657b7837185f64c2692) processes the standard seven-byte CallInformation record. Its voice predicate accepts typeVoice0 but skips standard VoiceIP2, and its preferred formatter selects CDMA or the GSM/UMTS/TD-SCDMA parser family while excluding LTE4. This version adds VoiceIP2 to the existing voice branch without rewriting QMI bytes, state, IDs, direction, multipart, ALS or remote party information. The original Voice0, OTAPA6 and all other branches retain their original behavior. The four-instruction region and targets are matched exactly before installation; the emitted island instruction sequence was inspected.

For an actually retained primary Eureka backend, with all operation hooks qualified, LTE4 selects the original3GPP formatter family. This is a parser selection, not a changed network RAT or fabricated CS registration. The actual LTE field in CallInformation/CallInfo remains unchanged. Other modes, subscriptions and objects continue through the original selection. The original handlers own lifecycle changes and callbacks; no conversation/connected/end result is manufactured.

Host compilation and signing completed. Physical numeric type/mode evidence and end-to-end calling remain device qualifications.346 adds bounded numeric-only physical state diagnostics to confirm those fields and extends the keyboard glyph fix to the actual InputUI host.346 was temporarily booted but did not enumerate USB within three minutes; its停点 is not yet known. The user has been asked to return REC to read pstore. No startup or call success is inferred.

CloudGame was user-confirmed working on344. The matching current GPU/runtime is retained; no GPU rebuild is included here. No full-system backup, image comparison, benchmark or test suite was performed.
