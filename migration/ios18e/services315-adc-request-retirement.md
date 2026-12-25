# services315: release the WCD938x ADC request pulse

PongSM8475/WCD938x, native22G100 arm64e.

314completed the actual SoundWire bank switch0->1 and104real AudioReach reads,
but4800returned samples were zero. Input publication correctly remainedfalse.
NothingOSS c402fcdb's wcd938x_enable_req PRE_PMU sets the ADC channel request
with wcd938x_tx_channel_config(ADC1,1), programs the mode and clock, and then
calls wcd938x_tx_channel_config(ADC1,0). For ADC1 that is ANA_TX_CH2 bit6.
The local route set that bit and never released it. Add the actual final
clear/readback after ADC_LP mode and clock programming, preserving the same
AMIC1/micbias1/gain6/DP0->masterDP2/TXdec2 configuration.

Do not weaken nonzero PCM, real completion and stop-retirement qualification.
No calibration, OTP or factory NV is changed. Keep native playback independent,
314's fresh LTE/NR signal bridge and311's upstream GPU update/call capability
correction. Kernel build, deployment and device outcomes are recorded separately.
No test/benchmark/image verification/fullbackup/reboot timer is introduced.

The SystemStatusServer image is now observed by its exact22G100 UUID in the
existing dyld callback, scheduling the guarded native signal-event install on
SpringBoard's main queue only for that image. This avoids relying solely on the
first20seconds of startup and schedules no work per unrelated loaded image.

The initial installer was interrupted before any phone write receipt existed.
The abandoned315temporary mount was detached; its uncommitted shadow was not
reused. A fresh current-OS on-demand run committed577536actualbytes after229MiB
reads. Matching315kernel/map/runtime used; Data/SystemOS preserved. No backup.
