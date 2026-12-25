# services314: commit the physical SoundWire bank and parse NR signal

PongSM8475/WCD938x/A730, native iPhone17,2 iOS18.6.2/22G100 arm64e.

313completed104real DSP READ_DONE replies and4800samples after correcting the
V2 reply layout, but the samples were zero and input remained unqualified.
The original Nothing SoundWire1.7 driver commits configured ports by a broadcast
special-command15/device15 write to SCP_FRAME_CTRL_BANK, after configuring the
inactive master frame. Merely writing both port banks does not perform that
commit. Add the real50x16frame,4.8MHzbus/3SSP configuration and broadcast. Require
actual master bank transition plus special-command completion; reject CMD_ERROR
and timeout. Never write FORCE_BANK_SWITCH_SUCCESS. Publish the observed before/
after bank and frame control for physical qualification. All PCM ownership and
nonzero100-period/stop checks remain.

313LTE GetTxRxInfo returned physicalNoRadio93 while native RAT had advanced and
GetSignalInfo replies were26bytes. The previous parser accepted only LTE14 and
ignored the standardNR17(RSRP/SNR) report. Add actualNR measurements alongsideLTE,
with version2of the internal48byte snapshot carrying the measured QMI interface8
or12. Choose radio-specific valid ranges and four RSRP thresholds; do not force
a RAT, signal level, service state or network identity. Preserve any native
nonzero display value and primary-subscription/freshness checks. Feed the same
real model to the original guarded SystemStatusServer callback. Remove the
now-unhelpful repeating LTE-only diagnostic0x20/0x5a requests; retain standard
SignalInfo polling and physical indications.

Native kernel and final IMS/radio adapter compiled, freshPACclosure27components/
0unresolved. Record device outcomes separately. Keep311upstreamGPU/Turnip and
actualIMS capability/caches. No tests, benchmarks, fullbackup, imageverification
or reboot timer. Use the current on-demand ADB socket/nativeAPFS updater.

Actual314device: installed614400OSbytes/238MiB on-demand reads. Fastboot
sending2.692s/booting10.175s returnedOKAY; USB paired/session/diagnostics all0.
The physical SoundWire bank moved0->1 with the real completion, framecontrol
0x2010f; microphone route stage8. Capture returned104completions/4800samples
but allzero, so captureQualified remainsfalse. This did not solve recording.

Actualradio snapshot is nowversion2/48bytes, interface12(NR), RSRP-93/-94dBm,
SNR13dB and advancinggenerations16->21. Native SpringBoard/callservicesd/imagent
queries derive1bar from fresh realNRsamples. TU VoLTE supported/enabled/available
remain1/1/1 and physicalIMSregistration/voice/SMS2. This establishes the stale
LTE-only parsercause; visualstatusbar and actualcall/SMS outcomes still need
user/deviceobservations. The threebounded captures completed and thephone
is left running, withoutautomaticREC. No capturednewCP/SMMUfault in these logs.
