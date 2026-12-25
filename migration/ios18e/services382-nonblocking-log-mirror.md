# Optional log mirroring and retained native locks382

381 actually timed out on the global _log_lock. The waiting thread was the
modem owner calling IOLog from status reception; the owning CPU was in
putchar/__doprnt. Original panic/addresses and exact segment symbolication
are retained in the device log directory. This is concrete log-path
contention, distinct from the previous timer/zone stack observations.

The prior two Pong spin-wait overrides did not solve the fault and are
removed from source/series. Original XNU/Sheng mutex/ticket-lock semantics
and all timeout/panic thresholds are restored.382 instead gives only the
optional os_log-to-msgbuf mirror a try-lock entry. Contention increments
its existing dropped-message counter and returns from that mirror; the
original unified log path continues. Ordinary BSD log readers and their
required locked operations are unchanged. No hardware completion, fault
or panic result is fabricated. Replay scanning is capped at one actual
message-buffer extent, including zero bytes, avoiding an unbounded wrap.

Routine per-packet call/SMS and repeated successful status console lines
are deleted; real QMI state, error counts and bounded ring metadata remain.
GPU periodic statistics now require the existing pong_gpu_trace opt-in;
actual fault/error handling, fences and cache/DMA ownership are unchanged.
Native USB, kernel cellular state APIs and381 rootful/Sileo removal remain.
No optional USB-failure reboot, Data reset, backup or interactive automation.

Build/install/device results are separate. Log contention relief does not
qualify native USB sessions, complete cellular migration or call audio.
