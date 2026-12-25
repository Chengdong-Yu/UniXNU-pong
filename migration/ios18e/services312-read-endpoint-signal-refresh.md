# services312: capture buffers and fresh physical LTE samples

Target: PongSM8475 / iPhone17,2 /22G100 / arm64e.

311passed actual WCD938x setup to microphone stage8, but native capture remained
unqualified (stage7/error22). The original optional HCONTROL/word-length failure
is crossed. No input success was invented. The upstream AudioReach protocol
provides PARAM_ID_RD_SH_MEM_CFG0x08001007 for explicit read framing and V2 replies
with separate data size and offset. Configure one frame per read with no metadata
buffer; use page-aligned4096byte owned slots within the existing32KiB capture
partition, rather than960byte strides. Playback/capture partition bounds are
statically checked. Status, offset, length, token, mapping and ownership validation
remain required. Preserve first fault stage/error and last reply length/offset so
outer graph shutdown cannot erase the actual failing boundary; no PCM is logged.

311generated one real LTE sample that derived4bars, but it was stale for later
native consumers. Add read-only standard NAS GetSignalStrength0x20 every10seconds,
with the public RSSI/RSRQ/LTE-SNR/LTE-RSRP request mask0xe1. Parse its separate
LTE TLVs, not GetSignalInfo's different0x14 layout. Only successful matched
physical measurements publish a fresh primary sample; absent/invalid RSRP does
not become bars. Existing GetSignalInfo and unsolicited measurements remain.

The user-operation Dial/RawSend0x20 trace gets an independent bounded budget,
so startup WMS notifications cannot hide later attempts. No number or SMS body
is logged. Retain311's physical IMS configuration/CSD-cache correction and the
qualified upstream GPU runtime/Turnip plugin. This is not a successful-call claim.

Source references: Linux sound/soc/qcom/qdsp6/audioreach.h (V2 shared-memory API),
libqmi data/qmi-service-nas.json and src/libqmi-glib/qmi-enums-nas.h. Host compilation
and actual device outcomes are recorded separately. No tests, benchmarks, full
system backup or image verification; no ordinary/panic reboot timer.

The actual22G100 SpringBoard manager consumes STTelephonyStateProvider in
SystemStatusServer (UUID8664d15448f6325795c8b76e4957a592). Its native
signalStrengthChanged:info: ABI is v32@0:8@16@24. The adapter now maps only
fresh physical primary LTE values into that actual incoming signal model,
then invokes the original native callback on its original queue. Nonzero
native values and other subscriptions remain unchanged; no status-bar view,
SIM state, RAT or signal constant is overridden. Guard class/image/UUID/ABI
before installing; retry boundedly during startup.

Host final kernel compilation completed with returncode0. Fresh PAC bindings and
closure contain27native components and0unresolved targets. The final IMS/signal
library was compiled after the SystemStatusServer callback change. Device
qualification remains separate from those host results.

Installation committed585728actual OS bytes after266MiB on-demand reads.
Data/SystemOS were preserved; the installed311GPU plugin was retained.
The phone transitioned to REC through its USB command and was connected on
ADB5037 for this update. No backup or reboot timer was introduced.

Actual312USB/native paired sessions succeeded. DSP reports successful data
returns but the physical first rejection is stage13: data_size96 and interpreted
offset32140723. This is a decoder-layout discrepancy, not a WCD/rail failure.
The native input remains correctly unpublished. See313for the official
AudioReach V2 format correction; do not describe312as a recording success.
