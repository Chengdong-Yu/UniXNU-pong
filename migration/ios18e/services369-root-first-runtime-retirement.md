# Root-first publication and runtime retirement

## Observed368 failure

The real UFS transport, OS and SystemOS block devices were present. APFS
selected OS checkpoint1447 and SystemOS checkpoint19, but the OS volume
IOMedia UUID never appeared before the original root-device deadline.
Root UUID was D40FC672-4112-4A92-9C28-F85A0FAC3BFB. A bounded native read-only
APFS mount of the connected OS found this same UUID and readable root and
SystemVersion.plist. This excludes a wrong selected UUID; it does not prove
every iOS APFS path is healthy. No Data reset, restore or backup was used.

## Changes369

Publish the actual OS block device alone before root. Only after the
existing unique UUID, BSD identity and UFS-window ancestry checks bind it
is the auxiliary worker scheduled to publish SystemOS, followed by Data.
The later native cache/Data mounts still require their actual volumes.
This removes pre-root auxiliary-container matching from root discovery;
no fake IOMedia, timeout extension or panic suppression is introduced.

Firmware reads return ENXIO while rootvnode is absent. Existing callers
retain bounded retry behavior; they no longer issue repeated doomed
pathname lookups before a root exists.

Remove retired port-only capture tools, GPU collector and UI observer,
including compilation, adapter, packaging and launchd cache references.
Existing-device retirement uses the normal changed-block updater. Default
trial disables GPU tracing and removes the boot-snapshot option. Native
Apple logging, USB, recovery and real hardware failure snapshots remain.
Remote cleanup is PR19, based on actual remote main08c1f94; it does not
replace the newer local hardware and telephony work.

## Audio integration review

Actual367 microphone returned1004 READ_DONE /48000 frames, with zero primary
and reference samples. DMA is mapped write-combine/noncached; there is no
basis to publish zero PCM as a working input. The368 no-XO-shutdown mode2
matches the actual factory endpoint but was not observed because root failed.

Receiver HAL and left-TFA receiver profile exist. They currently serve the
media graph; no real modem hostless voice graph is opened. Missing pieces:

- VCPM port4, actualVSID0x11c05000, voice subgraphs and control links.
- Owned OOB command/calibration DMA, independent map handles, actual ACK,
  graph stop/deregister/unmap lifecycle. Existing64KiB audio lease is full.
- Actual modem-call state delivery to the audio worker independent of the
  bounded diagnostic logging budget; DSP callbacks must not wait for APM.
- Native route/mute operations applied to that real voice graph. Existing
  AUDIO SetMute NotSupported94 must remain an error until implemented.
- Nonzero physical microphone input and actual receiver/speaker downlink,
  plus required audio-PD modules for the factory voice processing graph.

Private ACDB/calibration and firmware are not repository contents. Parsed
factory graphs or successful call timers are not evidence of working audio.

## Validation

Native369 kernel and cleanup-only/current init/UI compile successfully.
Device root, capture, voice and rendering results are recorded separately
below after the trial; no functional success is inferred from compilation.
