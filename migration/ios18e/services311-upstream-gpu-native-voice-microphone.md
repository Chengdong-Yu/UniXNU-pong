# services311: upstream GPU, native voice capability and microphone port setup

Target: Pong SM8475/A730, iPhone17,2, iOS18.6.2/22G100, Darwin24, native4KiB, arm64e.

## Starting device evidence

The310user trial still ended calls immediately and failed ordinary SMS.
The physical IMSA registration, voice service and SMS service were registered,
but native TU reported VoLTE supported0/enabled1/available1. Captured wire
metadata did not establish that a Dial/RawSend reached the modem. Availability
alone is not a successful call. The currently repeated VoiceMemos crash files
retrieved in311 are the same historical files from304, not new310crashes.

## Native voice capability

Publish `PongIMSConfigurationAcknowledged` only after the actual matched IMS
SetServicesEnabled0x8f success; revoke it when the settings endpoint goes away.
The22G100 CoreTelephony adapter maps this proven configuration ability and
actual0x90 readback into the primary VoLTE capability dictionary. All native
carrier provisioning fields, NSError results, non-primary subscriptions and
other capabilities remain native. The native CSD dictionary cache and transient
call-availability cache are refreshed independently on CSD's own queue using
its real subscription. No Dial, SMS, SIP registration or audio result is invented.

## Microphone

The original SM8475 SoundWire TX path marks HCONTROL and word-length fields
SWR_INVALID_PARAM and omits their writes.310incorrectly wrote HCONTROL0xff,
causing actual CMD_ERROR at slave register0x126.311omits these optional writes,
preserves mandatory interval/offset/lane/channel readback and keeps the real
nonzero READ_DONE/stop qualification before publishing native microphone input.

## Signal

Keep matched primary NAS response/indication routing. Accept the six-byte
public LTE prefix when a physical TLV carries trailing extension fields;
record bounded TLV type/length metadata if the prefix is absent. Unknown fields
are not treated as a measurement. Freshness, RSRP validation and native nonzero
carrier display values remain authoritative. Actual screen bars are pending
this candidate's observations.

## GPU upstream input and optimizations

Core merged origin/main75f3542; local merge d940957 and pin alignment237f823.
AdrenoMetal54ac1a0, Adreno7402a91aa1 and metal2vulkan555b13d5 are the qualified
upstream inputs. The later standalone metal2vulkan development head is not claimed.
Apply AdrenoMetal's11runtime patches and Pong's bounded stage-summary adaptation.
Bridge API changes use Device's actual format alignment query, preserving hardware
limits. Upstream worker lowering, explicit commit/submit and persisted pipeline
records are enabled. Real page ownership, fences and PAC callback rewriting remain.

Turnip uses one mutex-protected process VA allocator because all VkDevices share
one native client. Submission cuts prefer independently initialized primary command
buffers within Pong's negotiated128IB ABI1 limit; continuation command buffers do
not become safe cut points. No A740 MMIO, dual-ring preemption or unqualified
concurrent-binning mode is enabled on A730.

## Host and deployment

Rust arm64e release/fatLTO, ObjC frontend, PAC callback rewrite and native Turnip
compiled. No tests, benchmarks or image verification ran. Kernel/map/closure and
actual device results are tracked separately. The updater reads current OS ranges
on demand and writes native APFS write requests only; no full-system backup and
no reboot timer. This record does not claim calls, SMS or recording are fixed.

Installer integration initially reused its block-device variable for the bundle
path. The native HTTP reader then rejected that path type; the first attempted
changed-block write used a nonexistent host path and failed, with no completed
ranges recorded and the storage pointer still310. The temporary device detached.
The bundle destination now has an independent variable, and the update is retried
against the unmounted current phone, without reusing the failed shadow.

## Actual311device result

Installed44167168actual OS bytes after237MiB on-demand reads. Fastboot sending
and booting both returned OKAY. USB CDC and native MobileDevice paired/session/
diagnostics transactions all succeeded. Three bounded live captures completed;
no reboot timer or host return-to-REC step ran. Physical IMS registration/voice/
SMS remain2, and the native TU supported/enabled/available flags are now1/1/1.
Actual call and SMS success still require the user's own attempts.

WCD938x microphone setup now reaches stage8 instead of failing at register0x126.
Capture still fails at its buffer qualification (error22); native input correctly
remains unpublished. The initial real LTE sample derived4bars in baseband-paths,
but later consumers found it stale and still returned0. These are remaining
problems, not311success claims.312adds explicit read-endpoint framing/page-aligned
owned buffers and a separate standard NAS GetSignalStrength query.
