# Native NAS capabilities and reply routing

258 repairs the current firmware namespace through actual native APFS
write requests. Native path reporter now returns0 for both standalone and
personalized firmware Info.plist. ABM has a real boot-ready timestamp and
no boot failure reason. Its next actual failures are ATCS timeouts on NAS
45/4f, repeatedly tearing down native registration contexts. Physical
PAS/QRTR, UICC/IMSI and IPA/WAN remain ready; ONLINE still returns actual
DeviceNotReady52, no mobile IP packets yet.

Add actual NAS GetSupportedMessages1e discovery using the public libqmi
response's10/uint16-length byte bitmap. Publish only a matched successful
physical reply, bound8192bytes, and revoke on modem linkdown. When the
physical bitmap explicitly excludes an iOS request, return the true QMI
InvalidQmiCommand71 result rather than waiting for a non-existent modem
operation. Unknown capability remains unknown; timeout never becomes
absence. Known supported requests retain actual routing and errors.

Record NAS queued/sent/received/unsupported counts for the blocking45/4f
and real24 request. Expose actual endpoint outstanding credits in the
existing modem snapshot to distinguish queued flow pressure from an
accepted request lacking a physical response. No synthetic credits,
registration, SIM, addresses, packet success or fatal-error suppression.

Compile native259 kernel, derive fresh bindings and stage matching
firmware namespace through on-demand current-OS ranges. No full OS
backup/capture. Commit native APFS write requests only; keepData128,
user media and all working board services. No reboot timer.
