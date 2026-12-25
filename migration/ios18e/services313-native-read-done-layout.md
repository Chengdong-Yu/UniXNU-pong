# services313: physical AudioReach V2 reply layout

PongSM8475, native iPhone17,2 iOS18.6.2/22G100 arm64e.

312physical WCD938x routing reached microphone stage8. The matched DSP READ_DONE
reported success,96data bytes and a supposed offset32140723, producing the real
first failure stage13/EINVAL. The Qualcomm AudioReach engine's own
[rd_sh_mem_ep_api.h](https://github.com/AudioReach/audioreach-engine/blob/5562c141d04d0e2c7dffe0432daff4c9bfb52445/fwk/api/modules/rd_sh_mem_ep_api.h)
resolves the discrepancy: V2 has14u32 words and no inline offset. The word after
data_size is timestamp_lsw, followed by timestamp_msw,flags,num_frames and the
separate metadata-buffer response. Per-frame offsets belong to that separate
metadata buffer. The previous local/selected Linux-derived60byte interpretation
cannot be applied to this physical56byte API.

Decode the actual56byte minimum and retain the DSP timestamp separately from the
CPU clock domain. PCM starts at the returned owned data-buffer address. Validate
status, mapping handle, module, token, slot, byte length and alignment as before;
reject nonempty unrequested metadata. No bounds check is bypassed and no input
service is published until100real nonzero periods and actual stop/retirement pass.
Keep312's explicit single-frame endpoint configuration and owned page-aligned slots.

For signal sampling, add public NAS GetTxRxInfo0x5a on the existing status control
point (LTE8, signed-byte input). Only a physically tuned RX chain with valid signed
RSRP in tenths of dBm updates the primary sample. Preserve native fresh-value and
subscriber checks; unknown or untuned chains do not manufacture signal bars.
Existing0x20/0x4f replies and native SystemStatusServer callback mapping remain.

Preserve311's upstream GPU runtime/Turnip integration and physical IMS capability
cache correction.312remained physically IMS-registered and native TU flags were
1/1/1; actual user call/SMS success remains unqualified. No tests, benchmark,
full-system backup, image verification or reboot timer. Host and device outcomes
are recorded separately.

The first313installation attempt blocked in a macOS fork child's close() while
serving a native APFS read; no installation receipt or phone writes had begun.
The temporary313-only DiskImages helper/mount was discarded. The reader now
uses the existing ADB server's raw exec transport directly from HTTP threads,
avoiding fork/descriptor-close dependency on the filesystem being served.
A fresh on-demand retry committed581632OS bytes after232MiB of unique source
ranges, preserving Data/SystemOS and the311GPU plugin. No full backup.

Actual313result: corrected56byte decoding produced104realREAD_DONEs and4800PCM
samples with offset0/status0. Samples werezero, so physicalcapture stayed
unqualified. This confirms the decoderfix without claimingrecording.314then
completedrealSoundWirebankswitch;315releasesfactoryADCrequestpulse.
