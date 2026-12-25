# Query and enable the native cellular-data preference once

275 actual board fix completed physicalNASregistration1/PSattachment1,
ONLINE0,49QRTRservices and successful realDPM/WDA/IPA handshakes. Native
PDP families remain0/blocked1 and no mobileIPtraffic is claimed. User-visible
Settings feedback is pending. Do not replace native data policy with a
fake interface or forced WDS dial outside CommCenter.

Inspect original22G100 CoreTelephony UUID075772c9f3df3f2f8d53008eed17d8b5:
_CTServerConnectionCreate(allocator,callback,context); GetCellularDataIsEnabled
(connection,bool*) and SetCellularDataIsEnabled(connection,bool). The actual
64-bit CTError result remains untouched; runtime symbols must belong to
that same image and are signed as realarm64e function pointers.

Extend the existing bounded native path helper to query actual state.
An explicit root-owned goal-specific policy permits one native enable
request if current query succeeds and reports disabled. A rootData receipt
is consumed before the request, recording an attempt (not success), so
later userOFF/flightmode choices are not overridden on subsequent boots.
NativeRPC errors and post-request actualquery are recorded, never turned
into success. No nativeCommCenter code patch, ticket, SIM/IP invention or
newpermanentauto-enable loop. If the policy is absent this is read-only.

Reuse the exact current275kernel and bootADT. Only replace the path helper
and stage the explicit policy via current-OS native changed-block writes.
No fullbackup or kernel rollback. Keep native automatic screen idle and
physicalpowerkey, with tapwake/forcedscreenon disabled. No reboot timers.
Host/helper build and actualpolicy/WDS/device results recorded separately.

Actual276: helper compiled/signed after finalPAC symbol handling; exact
275kernel and boot image reused,569344OSbytes changed after218MiB on-demand
reads. Fastboot Sending2.694s/Booting10.176s OKAY.314240liveUSBbytes and
repeat cold-boot49services/ONLINE0/NASregistration1/PSattachment1, realWAN
handshake ready1/error0. No captured MPSSfatal. Native helper reports
GetCellularDataIsEnabled type0/error0/enabled1 and exits0. Because actual
setting was already enabled it sent no enable RPC. The one-shot policy is
consumed, so it cannot override subsequent userOFF choices. This proves
nativeglobaldata policyenabled, not a WDS data session: allPDPfamilies0,
blocked1,TXRX0 remain. Next inspect native subscription/context/postponement
policy per the guide. UI feedback is pending, goal remains incomplete.
Phone left running with no reboot timers; no backup or payload readback.

Later bounded REC functional read of actual native ABM state confirms
BootFailedReason empty and BootIsReadyTime current. Native reporter from
this trial verifies all19expectedMav24members present/readable,0empty
payloads, bothactualpaths stat0. The old log-bb reset messages end before
275 working registration and are historical, not present276failures.
Next native appender ABI audit: selector9 is restartDormancyCheck(noargs),
selector7 getStatus returns184bytes, ipcContextConfig native function is a
return0stub. Do not copy upstream blanketzero success for unknownoffload.
Original readonly restoreOS/SystemOSmountedforABIinspection,not a backup.
No further native code change deployed; exact275kernel/276runtime booted
again as277observation so finalphone remainsrunning.

Final277observation of unchanged275kernel/276runtime: nativeiPhoneUSB
enumerated; valid25secondcapture again reports49services/error0, realWAN
ready1 andNASregistration1/PSattachment1, no observedMPSSfatal. Finalphone
left running; no hostreboot aftercapture. MobileIPstillTXRX0/unqualified.
