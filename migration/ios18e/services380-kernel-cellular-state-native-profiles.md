# Kernel cellular state and native protocol profiles380

379 is the first migrated native USB candidate to enumerate an original
AppleUSBMux configuration on the Mac. Real VID05ac/PID12a8, one configuration
and iPhone product descriptor were observed. Native Mux connection to62078
returned0, but lockdownd QueryType timed out. Native services/pairing are not
qualified. The user manually returned REC. Actual Data logs show original
lockdownd starting, reading iPhone16,2 but missing product-id, baseband class
and certificate-protocol selector, selecting the old certificate path.

380 adds selected original D84/22G100 product catalog ID, baseband protocol
class3 and lockdown certificate profile1 to the software ADT configuration.
These are static original software selectors, not Apple certificates,
physical serials or an activation/attestation result. Real certificate checks
and errors are unchanged; the physical baseband remains qcom,cape/X65/PAS4.
No lockdownd image patch or injection is added.

PongCellularController/UserClient exposes an explicit read-only versioned
kernel snapshot to administrator/entitled independent services: physical
transport/PAS/ready, card states, serving registration/attach/RAT, IMS fields,
raw signal and owned VOICE call list. State is copied under one lock, then
transferred to user memory after unlock. Unknown values and actual timestamps
are preserved; no subscriber number, credential, certificate, arbitrary QMI
writer or fabricated native model is exposed. This is a real boundary for
independent service consumers; it is not a claim that remaining in-process
adapters have been replaced. Those paths must be removed only when their
native/service replacement is ready.

The379 panic is an actual preemption-disable timeout in an IOTimerEventSource
callback waiting for an IOWorkLoop gate, through lck_mtx_lock_contended.
Pong's bounded adaptive spin previously executed unbounded architectural WFE
before checking its deadline again.380 uses a non-suspending YIELD only in
this Pong adaptive-spin loop so the existing deadline/AST/owner checks and
sleeping turnstile path remain reachable. No lock owner, completion, panic
or timeout threshold is faked or suppressed. The concrete device outcome
still requires observation.

No USB-failure automatic reboot, backup, Data reset or interactive automation.
Genuine panic-to-REC remains enabled. Source/build/device evidence are separate.

The diagnostic-only baseband_assert18.h, baseband_call18.h and
native_outbound18.h process hooks are deleted, with include/install calls
and manifest entries removed. Matching boot/IMS runtime libraries were
rebuilt successfully for retirement before the next boot. This removes
assertion and outbound-observation image/method changes; functional native
IMS/RFS/PDP/call compatibility remains separately tracked and is not claimed
replaced by the new state API. The full380 kernel also compiled successfully.
