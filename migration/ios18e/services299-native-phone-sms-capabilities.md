# Native phone and SMS consumer hardware capability integration

User confirms calls still cannot be placed after actual IMS registration.
Keep the full active goal: actual native calls/SMS, microphone/receiver,
registered IMS and persistent island. Physical registered IMS/voice/SMS
availability does not qualify an iOS dial or a delivered text message.

Inspection found the phone process was selected for the USB/board adapter
but excluded from its reviewed native MG direct-entry consumer list. Both
MobileSMS and imagent were absent from adapter selection. As with the
already-fixed Settings/ControlCenter hardware gates, native direct-cache
queries can still report no modem/telephony in these consumers despite
physical IMS registration. Add these actual native consumers, canonicalize
original sms to physical SMSCapability, and give SMS consumers the same
matched-physical-primary IMS model. Never fabricate message/call success,
voice media, iMessage activation, contacts or credentials. Preserve all
native permission errors and modem results. No automatic call or SMS is
made; actual user-initiated attempts are needed for delivery qualification.

This is a scoped userland follow-up using exact297 kernel/ADT and actual
registered hardware, not a replacement dialler or fabricated SMS service.
Host/build/deployment and user operation outcomes follow. No backup,
Data reset, benchmark, PR/push or automatic reboot timers.
