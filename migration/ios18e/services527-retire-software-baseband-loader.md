# services527: retire nonexecuting Apple baseband download endpoints

Removed the software PBL/Sahara provider, simulated HELLO/register/profile
responses and the SendImage path that read/discarded Apple firmware bytes while
reporting a successful download. It no longer publishes those native protocols.
Only actual `qmux1` and `qmux2` channels over the physical MPSS QRTR owner remain.
Their exclusive ownership, real asynchronous reads/completions, QMI errors and
actual discovered service routes are preserved. Real firmware startup remains
with Pong's MDT/AOP/PAS/SMP2P/QRTR owner, not native Apple firmware emulation.

The private BSP chip-info reply used the Apple loader's software profile ID,
not the physical X65. It now follows the existing unsupported path. Removed that
unused profile build flag/configuration and the sole synthetic boot identity
constant. Genuine DMS/physical hardware identity remains unchanged.

Read abort still completes actual pending reads. An unimplemented selector7
operation no longer returns empty success. Native board control retains its real
PAS power/readiness queries and explicitly owned manager software state; reset,
power-off and unimplemented hardware operations retain unsupported results.
No original CommCenter/BBUpdater file, job, method or image is modified.

The native Apple boot controller may now report its real missing loader backend.
This is intentional source retirement, not a claim of complete native telephony.
Independent own cellular sources are preserved and unactivated; IMS adaptation
is paused. Source/lexical/whitespace audit only, no compile or device operation.
Cleanup and native boot audit still precede upstream integration, matching build,
authorized clean system installation/Data erase and boot.
