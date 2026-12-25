# Dual microphone clock and factory voice media route

## Qualified calling progression and remaining media

The user confirms that365 can dial normally and show actual call duration. There is still no received speech and no microphone indication. Native phone state progression is therefore improved; acoustic audio is not qualified. Paired diagnostics from the actual365 PongAudio return1004 capture completions,48000 samples, nonzero0/peak0, stage7/error60, codec stage11 and valid SoundWire1.7/device1. Input qualification remains false and its native input endpoint is correctly unpublished. No indicator is fabricated for a nonexistent active microphone stream. Receiver requested/active route is0 and receiver profile readyfalse; no native Receiver StartIO has yet been demonstrated.

## Concrete hardware clock correction

The codec route now has two analog paths, factory AMIC1/ADC1 and AMIC5/ADC4. Both request4.8MHz. NothingOSS swrm_update_bus_clk sums active master-port rates, so their aggregate is9.6MHz. swrm_get_device_frame_shape then uses UC0, lane1/lane2 and sample interval=((bus*2)/port_rate)-1=3. Codec DIGITAL_SWR_TX_CLK_RATE was already programmed for the dual-path9.6MHz clock, but Pong’s master frame remained the old single-microphone4.8MHz/divide-by2 frame, with both master/slave intervals1. This is an actual inconsistent rate/layout contract.

366 programs both slave banks and both master port banks to interval3, retaining original Pong UC0 offset0/lane1 and offset0/lane2, physical master ports2/3 and masks1/2. The real master bank commit now uses9.6MHz without source division and SSP period=(9.6MHz*2)/(50*16*4kHz)-1=5. It still requires the actual bank switch and special-command completion interrupt; no forced completion or synthetic PCM is introduced. DSP CODEC_RXTX/TX3 interface4 and channel mask bits2/3 remain the original board route. Native sample qualification must still observe real nonzero PCM and successful stop before publishing input.

## Factory voice graph inputs obtained

The original vendor_b logical partition was mounted read-only under /mnt/pong-audio-vendor, then unmounted after the bounded input pull. The actual board platform is taro. Only waipio_mtp/MTP_acdb_cal.acdb, sku_taro/resourcemanager_waipio_mtp.xml and mixer_paths_waipio_mtp.xml were copied to private local inputs. No firmware partition, NV or calibration data was written.

The public AudioReach graphservices ACDB parser atc2f46cfb34edb183429033a725b03cfd79a0dd8e was built as a local host utility. A separate device port’s query/schema code was read as a protocol reference; no amplifier values or foreign calibration are used. Querying this Pong’s actual ACDB produces RX35modules andTX40modules, graph connections, VCPM voice configuration and persistent calibration tables. VSID0x11c05000 is present in this board’s resource manager. Graph bytes/calibration stay private and are never embedded in the public source.

This reveals a real architectural gap: current APM media playback/capture graphs contain no modem mailbox/VCPM hostless voice RX/TX session. Ordinary media playback is not a modem downlink, and native call duration is not audio. Next integration must open the factory voice graphs/control links, register the owned persistent configuration by actual shared-memory handle, set VSID and rate/calibration keys, and connect the real microphone/speaker endpoints. The current GPR queue accepts512bytes, so large graph/calibration payloads require the real out-of-band APM command header and a dedicated owned mapping, not queue-size inflation or an untracked pointer. These inputs are prepared; no voice graph has yet been falsely announced as running.

## Build and observation

The new source kernel compiled successfully for22G100/arm64e, native4K and the actual current Data UUID. Fresh parent bindings/closure and matching boot must finish before deployment. Preserve365 compressed-image layout/cache fixes, Messages, working video, USB pairing, Data and user preferences. Use on-demand actual changed OS blocks and startup-only logging; no full backup, Data reset or automated calls/UI actions. Actual microphone counts and input publication after this clock correction are recorded separately. Receiver/downlink/uplink remain incomplete until real audio and route lifecycle are proven.

### Actual366 failed microphone qualification

The fresh27-component/zero-unresolved image booted successfully after401408 changed OS bytes/258MiB on-demand reads. Paired actual diagnostics verify MicFrameControl0x5000f, confirming that the clock/frame repair reached the device. Capture nevertheless remains1004 completions,48000 samples, nonzero0/peak0 and qualifiedfalse. The clock fix therefore did not establish microphone PCM. Native input remains correctly unavailable; no recording success or microphone indicator is claimed. Manual calls during this boot also expose the early physical-driver ownership gate repaired separately in367.
