# Native PDP observer lifetime, IPA command completion and requested ringtone

Target: Pong/SM8475/A730, native arm64e iPhone17,2 iOS18.6.2/22G100.

## Actual245 failures

The actual Nov10 CommCenter crash is SIGABRT from `std::mutex::lock()`
in `ApplePDPHelper::handleInterfaceChange`, not the older ATCS assertion.
The native22G100 factory constructs a data-plane observer, fails to open
the absent AppleIPAppender, then destroys the observer. Its original
destructor releases the SCDynamicStore without explicitly detaching and
draining the notification queue before destroying the embedded mutex.
The actual interface callback then accesses the destroyed mutex.

Preferences waits synchronously in CTCellularPlanManager's plan queries.
MobilePhone waits on PHApplicationServices.serialQueue, whose worker is
blocked in `_CTServerConnectionCopyDualSimCapability`. Both depend on the
crashing CommCenter. No synchronous response or SIM state is fabricated.

245 also confirms actual PAS15, SID5c0 native4K bank71, GSI EE0 event0 and
command12 STARTED. The physical card reaches READY; ICCID/IMSI are real.
These are not evidence of an initialized IPA WAN or mobile data.

##246 implementation

* Scope the observer-destruction adapter to CommCenter, build22G100,
  ApplePDPHelper UUIDa31175c9-d684-3287-b09a-a385269eccea and the reviewed
  native prologue. Detach the actual SCDynamicStore dispatch queue, drain
  callbacks already queued, then execute the original PAC-aware destructor.
  Do not register a fake AppleIPAppender, suppress mutex errors or replace
  native cellular replies. Apple's own [SC notification lifecycle API](https://github.com/apple-oss-distributions/configd/blob/main/SystemConfiguration.fproj/SCDynamicStore.h)
  provides notification cancellation using a NULL queue.
* Implement bounded, nonblocking IPA5.1 immediate-command submission with
  per-TRE retained payloads and actual GSI event-ring completion. Require
  matching channel12, real in-range aligned TRE and success/EOT before
  returning ownership. Timeout/error retains DMA and prevents dependent
  work. The QRTR worker does not spin for a command deadline.
* After real ordering-command completion, read actual SRAM geometry and
  initialize only NothingOSS IPA5.1's AP header and AP processing-context
  regions through DMA_SHARED_MEM. Do not overwrite TZ/uC/modem/filter/
  route regions or present AP-only initialization as INIT_COMPLETE.
* Convert the supplied139.728second MP3 locally to48kHz stereo ALAC16 M4R.
  Stage it at the two existing native Reflection resource paths, retaining
  the catalog and player. TLToneManager applies its actual default native
  identifier once for this explicit request, then preserves later choices.
  Catalog labels remain Reflection. Preserve other tones, charging audio,
  lock-sound preference, system volume policy and Data128.

Follow [UniXNU cellular layers and packet qualification](https://unixnu.com/zh/porting/baseband). Full filter/route configuration,
modem INIT_DRIVER/INIT_COMPLETE, WAN receive/transmit and PDP IP traffic
remain separate required steps. Do not advertise cellular connectivity
from an initialized command channel or a UI entry.

Host build and actual device outcomes are recorded separately below.
No ordinary reboot timer, automatic return to REC, PR/push, benchmark,
image digest or image readback is introduced.

## Actual246 device outcome

The native source kernel compiled and27-component closure reported zero
unresolved targets.80MiB changed OS bands were installed; Fastboot Sending
2.722s/Booting4.280s succeeded. Native USB returned and three bounded
captures completed. The user confirmed that Settings and Phone can open.
No CommCenter SIGABRT is present in these three captures. This qualifies
the observed improvement, not every cellular UI or long-running session.
Actual native startup logs confirm the requested track was selected
through TLToneManager; no audible playback claim is inferred from that log.

Physical mobile data is still unavailable. The immediate ordering command
has zero completions and returns timeout60 at stage5, retaining DMA. The
AP SRAM stage is correctly not entered. DPM/WDA reports actual rawIP2 and
QMAP5, but DMS remains OFFLINE3. Services247 investigates the actual GSI3.0
fetch/QoS and firmware scratch layout rather than bypassing completion.
