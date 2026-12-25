# Early QMI call identity and primary microphone

## Actual366 observations

The user reports that calling again remains Calling, and microphone remains unavailable.366 actual audio diagnostics confirm that the master clock frame changed from0x2010f to0x5000f as intended, but capture still returns1004 completions/48000 samples with mono nonzero0/peak0 and qualification false. Clock alignment alone did not establish physical PCM. This failed result is retained rather than reported as successful recording.

Actual call metadata is decisive: successful physical VOICE Dial0x20, callID1 transitions through4/1/5/3(CONVERSATION)/8/9, but native callback records for response/dialed/media/alerting/end all show owner0/bound0/same_identity0. CallController logs ends by Baseband, not IMS. The selected physical driver exists before the native IMS wrapper is associated; the latter is selected only after call teardown. The previous ownership function required a live IMS wrapper even to record the successful physical Dial reply. Thus identical code could work on a later call with an existing IMS association yet lose a cold early call.

## Concrete call fix

367 recognizes the actual retained physical QMI driver’s owned delegate when binding its successful Dial reply, independently of later IMS wrapper selection. It does not match by number/time or synthesize a UUID. The real callID is bound to the actual initiating native CFUUID, and existing original CallInfo copy/destructor, PAC-safe continuation and actual callback values remain intact.

The optional flash-info wait now also covers such an early owned successful QMI call, but only when the actual modem registry reports registered/enabled WWAN IMS voice. Unrelated drivers/slots and circuit-switched carrier policy retain the original query. Incoming/end driver-kind conversion remains separately gated by an actual live IMS wrapper, so earlier physical-driver identity alone does not relabel an unrelated call as IMS. No CONVERSATION or connected state is manufactured; the native parser still requires the actual modem indication.

## Microphone channel correction

Current capture averages two independent analog handset microphones into mono before counting nonzero samples. Those inputs are not calibrated stereo programme channels; direct averaging of primary and reference phases can cancel valid speech. The native mono endpoint now uses the actual primary handset PCM channel. Both physical channels have independent bounded nonzero/peak counters, exposed through real PongAudio diagnostics, so silence at source is distinguished from cancellation. Neither reference PCM nor fabricated samples are substituted for the primary channel. Native input qualification still requires real primary nonzero samples, real DMA completion and successful graph stop.

366’s aggregate SoundWire9.6MHz/interval3 fix remains. Modem hostless VCPM/mailbox audio graphs, native receiver route activity and microphone nonzero production remain incomplete; no audio upload/downlink or orange indicator is claimed merely from this source change. Factory calibration and graph preparation stay private.

## Build and deployment

Compile the scoped native IMS adapter and source kernel, resolve fresh27-component native bindings and build the matching boot/ADT. Preserve365 compressed-image layout/cache repairs, Messages/video and actual Data. Install only actual current OS APFS changes and capture startup; all GUI/call interactions remain manual. Append actual installation, callback ownership and independent channel counts after observation. The goal stays active until real calling audio and rendering are qualified.

### Host update trace encoding

The first367 update stopped before any phone write: fs_usage emitted a raw path byte that was not valid UTF-8, and the updater’s strict read_text failed. No installation receipt or pending guest write was created; the phone remained quiescent in REC on366. The updater now losslessly decodes filenames with surrogateescape while retaining identical ASCII disk/offset/size parsing, lost-event detection and native4KiB bounds. A fresh current-filesystem shadow in os-native-update-final is used; the interrupted host edit is never overlaid on the guest. This is a real host parsing repair, not image verification or a backup.

### Actual367 deployment and PCM result

The final update completed520192 actual changed OS bytes with214MiB on-demand reads; Data/SystemOS are preserved. Temporary Fastboot Sending3.398s /Booting10.131s completed. Native USB pairing/session/diagnostics return0. Actual primary and reference channel counters are both0, peaks both0, across1004 capture completions/48000 samples. There is no hidden phase cancellation: both source channels are silent, and native input remains correctly unpublished. This narrows further work to the actual hardware/DSP route. Early-call ownership changes still require an actual manual Dial response to qualify, with original call status retained. Do not claim microphone, receiver or modem audio success.
