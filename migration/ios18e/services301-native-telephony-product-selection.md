# Consistent native telephony product selection in phone/SMS consumers

The user retried300 and calls still ended immediately. The bounded actual
VOICE trace shows initial subscription bind success but no dial request
in the user-failure window; this points to native rejection before modem
submission, not a successful physical dial. Preserve this limitation until
actual later wire/call evidence establishes the remaining stage.

Original22G100 libTelephonyUtilDynamic UUID69bd09ef986b394199ff4575abe81584
TelephonyCapabilitiesGetHardwareModel initialization resolves the native
MGCopyAnswer symbol, checks IsVirtualDevice and HasBaseband, then reads
HWModelStr and parses the software telephony product. Existing board
adapter overrides selected software D94AP/mav24 only in CommCenter and
the private reporter. Phone, callservicesd and Messaging consumers could
therefore still parse an unknown Pong product and return unsupported
calling capabilities even after their HasBaseband answers were fixed.

Apply the same already-selected native22G100 software telephony profile
to callservicesd, MobilePhone, MobileSMS and imagent. Preserve physical
X65 firmware/SIM/IMEI/registration and every native call/message result;
no Apple hardware certificate or voice/call success is manufactured.
A single bounded native consumer snapshot reads TelephonyRadiosGetProduct
and native TUCallCapabilities values without placing calls or sending SMS.
The actual phone consumer/transport result remains the completion evidence.

Reuse exact300 kernel with privacy-preserving VOICE/WMS metadata and all
qualified actual IMS/PDP state. Only USB/board and actual-IMS model libraries
change through on-demand native APFS writes. No system backup, Data reset,
benchmark, PR/push, synthetic capability-result patch or reboot timer.
Full goal remains active for working calls/SMS, microphone and receiver.
