# Factory capture endpoint XO ownership

The user still reports silent speaker/receiver calls and unavailable microphone on367. Actual367 diagnostics distinguish both hardware capture channels: primary and reference nonzero/peak are all0 across1004 completions/48000 samples. This excludes simple phase cancellation as the source of the all-zero capture; native input remains correctly unpublished. No orange microphone indicator or successful recording is fabricated.

The actual same-device ACDB CODEC_TX3 endpoint configuration contains PARAM_ID_HW_EP_POWER_MODE_CFG=2. The public AudioReach hardware API defines mode2 as XO shutdown disallowed, while the generic path still sent mode0 (default/non-LPI).368 sends the actual board’s mode2 to the microphone codec DMA source and requires its real APM acknowledgment. Existing micbias/ADC/TXdec2/3, SoundWire9.6MHz/interval3, actual DMA validation and primary PCM qualification remain. This expresses a concrete factory clock ownership requirement; it is not a claim that zero PCM is already fixed.

The current vendor/ODM audio metadata was also inspected through owned temporary read-only mounts. ODM uses ext4 and was mounted read-only with noload; vendor uses erofs read-only. Both were unmounted after bounded reads. sku_cape and sku_taro generic MTP resource files were retained privately for comparison; their WSA codec endpoint cannot simply be substituted for Pong’s actual TFA/tertiary-MI2S route. No foreign calibration, amplifier values or firmware partition write is used.

The physical modem VCPM/mailbox hostless RX/TX audio graphs still need actual control-link/calibration/DMA/lifecycle integration. Native call timing and IMS status do not prove voice-media flow. The prepared actual Pong RX35/TX40-module inputs remain private. Current receiver route and microphone PCM are not qualified, and no Apple AUDIO NotSupported result is turned into a fake acknowledgment.

Build a fresh368 native kernel/map/boot with actual Data UUID; preserve the367 native early-QMI owner correction,365 Metal compressed-image/cache fixes and current Messages/video. Install only the candidate-matched namespace and actual changed OS blocks. Startup-only logs and paired audio counters determine the actual mode2 result. No automated UI or call is issued; leave the phone running. The full objective remains active until actual audio uplink/downlink, receiver/microphone and requested rendering are proven.

### Actual368 installation

Fresh native dependencies resolved27components with zero missing targets. On-demand installation completed368640 changed OS bytes with223MiB required reads, tracking pending=null and Data/SystemOS preserved. No full-system backup or readback was performed. The actual368 image is used for temporary boot, preserving the real367 call-state adapter and365 renderer. Device PCM and acoustic media outcomes remain separate from build/install success.
