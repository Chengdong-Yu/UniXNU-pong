# Actual call/SMS request failure localization

User retried299 after hardware-capability integration and still reports
immediate call termination/SMS send failure. Therefore299 does not qualify
native calls or SMS. Keep the active full goal, including real microphone
and receiver integration. Never place a call or send a message to an
unspecified recipient merely to validate a driver.

Add bounded metadata at the real QRTR boundary for physical VOICE9 and
WMS5 messages: direction, native message/transaction, byte count and actual
QMI error. Do not log dialled numbers, SMS PDU/body, contacts or identities.
This distinguishes a native rejection before transport from a real modem
refusal or missing reply/indication. Keep original requests and errors.

Review actual22G100 generated SMS hardware getter (MG UUID
21b225d34a7c3da2ab583eacee682f99, relative0x425a0) and add it to the existing
Pong hardware-only typed capability adaptation. Native Messaging consumers
can branch directly to this entry, bypassing the public question wrapper.
This advertises actual modem WMS hardware, never message delivery or
an active/valid SIM. Unknown questions stay original.

Original ABM log capture includes historical NAS timeout entries; these
are not evidence of a new300 call failure. No fresh physical call metadata
was available in older builds because only NAS/DMS/UIM were traced. Do not
copy old faults as current outcomes.300 host kernel compiled, fresh PAC
closure27/0 and matched boot completed; USB adapter compiled. Actual
deployment/user-initiated functional outcome follows.
No backup, Data reset, benchmark, fake registration, PR/push or reboot timer.
