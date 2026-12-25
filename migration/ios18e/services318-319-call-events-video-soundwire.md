# Native call events, video import and SoundWire clocking (318–319)

Target: Pong SM8475, native iPhone17,2 / iOS18.6.2 /22G100 / arm64e.

## Actual 317 and 318 outcomes

The user confirmed signal bars in315 and normal video decoding in318. Phone calls still end immediately and ordinary SMS still fails. Actual physical IMS registration, voice service and SMS service are all2. These values do not establish successful calls or SMS.

317 microphone qualification returned1004 real READ_DONE completions and48000 samples, all zero. 318 retains the same zero-sample failure. The input service remains unpublished. Receiver StartIO and acoustic call audio remain unqualified.

318 installed1900544 actual OS bytes after235MiB on-demand reads, with no system backup or Data reset. Fresh kernel closure has27 components and no unresolved targets. The private user-requested video was copied through paired AFC; the scoped mobile import job validated the existing LocalStorage group and exited0. No provided music or import helper is included in the public source.

318 native CSD created a call object, then immediately disconnected. The observed physical VOICE request40 succeeded; no Dial20 appeared in that capture. This distinguishes an early native failure from a demonstrated modem Dial rejection.

## Source changes

Map actual primary-SIM IMS capability and call-availability changes on every original CSD callback, using its existing queue. Previously a late callback could overwrite the separately polled physical state. Preserve native errors, other subscriptions, carrier provisioning and all call operations.

Observe the native DialService RPC separately from the older Dial RPC. Keep arguments, original result and PAC prologues intact; record only result codes and internal class identity, never addresses or message contents. The original failure is not converted into success.

When selecting installed software VideoToolbox decoding, remove both RequiredDecoderGPURegistryID and PreferredDecoderGPURegistryID: Apple's SDK explicitly states that either independently enables hardware decode. Suggest up to4 actual CPU threads using the optional ThreadCount property; retain the real property result. Propagate the actual CVPixelBuffer YCbCr matrix at the CoreVideo texture-import boundary before internal buffer locking. Do not infer colorimetry from resolution or alter decoded bytes. Exact22G100 CoreVideo UUID and prologue checks protect direct cached callers. The narrow import entry replaces an initial low-level IOSurface-accessor hook to avoid re-entering internal buffer locks.

For the actual AMIC1 path, clear the inherited TX decimator DMIC selector and perform the original AMIC HPF initialization.319 additionally configures the slave HOST_CLK_DIV2 bank controls, as required by Nothing's swrm_apply_port_config, and clears the master's sample-interval high byte. Neither was established by programming the master divider or ADC clock alone. Keep real register readback, DMA completion, nonzero PCM and stop-retirement qualification.

## References and remaining work

- https://unixnu.com/zh/porting/baseband
- https://unixnu.com/zh/porting/gpu
- Apple VideoToolbox/CoreVideo headers from the selected native SDK.
- NothingOSS SM8475 audio-kernel revision c402fcdb3a1523d10b15ef1123bced45456f7592: swr-mstr-ctrl.c, swr-slave-registers.h, lpass-cdc-tx-macro.c.

319 host compilation and device results must be recorded separately. Calls/SMS, nonzero microphone PCM and receiver audio remain incomplete until actual outcomes prove them. No automatic dial, synthetic PCM, fabricated fence, full-system backup or reboot timer is used.

## 319 outcome and320 follow-up

319 compiled and temporary-booted with27 components/0 unresolved bindings. Installed696320 actual changed OS bytes using265MiB on-demand reads. User retried; the call still ended immediately. Native CSD created CSDProviderCall, then ended; its native provider is TelephonyProviderDelegate inside CommCenter, which sends a REST dial request internally rather than calling the older exported CT Dial RPC. Do not mistake the absence of that RPC for proof that no native provider ran. Physical VOICE40 succeeded; Dial20 and WMS RawSend20 were not observed in this retry.

319 still returned1004 completed capture buffers/48000 all-zero PCM samples.320 finishes the original codec io_init by reading EFUSE_REG30 and restoring that chip's own sleep/bias trim into volatile SLEEP_CTL. The initial0x0e is only a startup value, not the final trim. No fuse/NV/calibration storage is written. Re-latch the factory0dB digital gain after enabling the decimator, as the original POST_PMU does.

The current phone vendor partition was mounted read-only to obtain its actual sku_cape mixer source. Its handset path confirms AMIC1/ADC1 plus AMIC5/ADC4, primary TXdec2/SWR_MIC4, gain6. It was unmounted before iOS boot. No Android microphone mapping or another board's lane was guessed.

320 also records each distinct unimplemented private QMI operation once in a32-entry bounded table; repeated startup probes previously exhausted the12-message shared log budget and could conceal later native voice/SMS gaps. Unsupported operations still return their real unsupported result.

320 host compile/closure passed and temporary boot succeeded. Installed704512 changed OS bytes with227MiB on-demand reads. Physical capture still returned1004 completions/48000 all-zero samples, so the trim sequence alone did not resolve recording. User again reported immediate call failure and a frozen interface after call end.

Native paired secure syslog relay is now readable using the host MobileDevice AMDServiceConnectionReceive API (actual inspected3-argument ABI), unlike CDC which mainly carried launchd/driver output. Idle CommCenter records include both SMS-ready-over-IMS and BB-not-activated, plus a carrier postponement state of kActivated. These are slot-specific paths and do NOT yet prove primary-slot activation is the call blocker. Do not patch/forge an activation record based on this isolated message. The native SMS readiness function at original CommCenter0x100fa6294 tests per-slot IMS readiness first, then a per-slot baseband-ready predicate. Actual call-attempt syslog must be captured before attributing the rejection.

320 was explicitly returned to REC after the user's freeze report to read the current GPU trace and newest crash data. No ordinary/panic reboot timer was enabled. The last source changes were compiled; remaining call/SMS/recording/freeze failures are not claimed fixed.

## 321 shared-stream fault isolation

The current320 trace has2166 submit records and2165 retirement records. Last unmatchedfence2584 belongs to backboardd(pid50),63 BOs. At277.50s the first recorded error is imported-page batch publication returning NotReady, followed by EncoderAbandoned/DeviceLost and cross-process surface import failure. No current SpringBoard/backboardd crash is recorded. A missing software retirement record alone does not prove the physical CP fence failed; pstore has no CP/SMMU fault snapshot for this event.

NativeAdrenoVm::fail unconditionally faulted shared stream routing after any failed VM transaction, including an inactive process table.321 checks actual installedTTBR0/TTBR1 and hardwareFSRs against the board's existing retained-owned-root admission callback before isolating an inactive failed owner. Its mappings/tables remain quarantined and the original request still returnsIOError. Only a confirmed different healthy retained owner keeps its shared stream untouched. Active/unknown ownership or any hardwarefault retains the original stream quarantine. A skipped stream write is recorded as Unsupported, not fabricated successfulMMIO. Emit a bounded first-failure record with actual transactionstatus, roots andFSRs to resolve the remaining failure cause.

321 fullkernel and matching27-component/0-unresolved closure compile successfully. Actualpostboot freeze/call/PCM results remain separate; this ownership correction does not claim working calls, SMS or microphone.

## 321 boot regression and323 startup ordering

321 did not reach mountroot or launchd. Recoveredpstore shows all UFS windows readable, GPU initialized, OS APFS checkpoint1275 and SystemOS19 selected, Data recovering unclean checkpoint98608, followed by repeated rootvnode-unset lookups. The current OS mounts read-only through the native host APFS driver, and original SystemVersion/launchd files are readable. Its expected root UUID matches the unchanged bootADT. The missing/present temporary policy filename is not treated as a required root input.

A second map using immediate known-working320 as an extra reference produced zero changed function/data bindings, so it is not claimed as a mapping fix.323 retains current321 source fixes and defers Data media probing until the actual OS root's UUID and UFS ancestry are bound. A separate retained worker then publishes the original Data window without changing its identity, geometry or contents. This removes unclean Data checkpoint recovery from the pre-root global filesystem matching barrier; failed Data publication still fails honestly. Actual boot outcome remains to be observed.

The final deferred-Data worker is prepared before OS IOMedia publication, closing the case where another CPU can bind root immediately. A single atomic provider ownership exchange prevents duplicate Data publication on repeated root lookups. Final source is rebuilt as324; the earlier323 compile predates this race correction and is not deployed.

The current system was read on demand in REC without a full-window backup. Its native APFS root mounts read-only and exposes the original SystemVersion.plist and /sbin/launchd.324 final source rebuild includes the Data-worker ordering race correction; source dependency check486files and structured porting record17areas pass. No calls/SMS/microphone success is inferred from these host checks.

Original22G100 QMIMav13ActivationCommandDriver queryActivationStatus sends BSPb001 followed byb003. The b003 response parser requests TLV5 and parses a large activation payload; it is not interchangeable with the software ActivationRegisterb00c indication. No fabricated TLV5 ticket/manifest is added. Primary/secondary readiness must be distinguished in the actual failing operation before altering this gate.

## 324 actual boot and black-screen fault;325 producer correction

324 restored native userspace/USB. The user then observed another backboardd/SpringBoard restart followed by black display. This failure has an actual CP/SMMU fault, unlike320's earlier unretired trace: FSR80000402, FAR/IB2 base08692000 with170dwords, IB1base22b39000, ASID16.08692000 is below the20000000 process VA start. Backboardd50 SIGSEGV and subsequent SpringBoard termination are recorded in the current console. Keep the physical GPU fault/quarantine; no manufactured reset/replay success.

325 validates published CP_INDIRECT_BUFFER and CP_SET_DRAW_STATE nested ranges against the current retained VM before CP execution, with bounded depth/work. Invalid addresses fail the actual submission before poisoning the shared hardware.

A concrete Turnip producer error was found: tu_cs_draw_state ignored tu_cs_alloc failure and consumed uninitialized tu_cs_memory. Allocation pressure could therefore emit an arbitrary nested address or dereference an invalid CPU stream. Replace that internal API with an explicit VkResult/output state and propagate failures in all current command-buffer, pipeline and autotune users; remove an unused unchecked dynamic-state helper. Never invent a BO or return allocation success. The native arm64e library compiles. Patch0024 stores the actual cumulative incremental changes. The fault source is consistent with this defect but a postboot observation is still required before assigning it conclusively.

The private user IPA was completely transferred through USB AFC (78294896bytes), but original installation_proxy could not start (send-message error, later service unavailable). The user explicitly requested an alternative manual install. Only the local private app bundle is re-signed ad hoc and staged for direct application-directory deployment with a scoped LS registration helper. No user application, signing customization or media is added to published native sources. Installation/actual launch remain separate from transfer and signing.

The actual324 backboardd crash is a null write in tu_init_hw<A7XX> from BeginCommandBuffer after GPU loss.325 additionally checks the real Vulkan device-lost state before initialization and requires successful initial command-space allocation before emitting unconditionally. This preserves the failure result instead of crashing through a null stream. The native arm64e Turnip library compiles and is signed with4KiB signature pages.

## 325 GPU creation regression and326 correction

325's actual300-second trace contains only display events and zero submit/retire events: Vulkan device creation fails immediately. The new command validator mistakenly required NativeAdrenoMemory::mapping(), but pageable system BOs intentionally have no permanent kernel VA.326 commandMapping creates a read-only WC mapping of the original retained pageable VM descriptor, with the same cache mode and no alternate physical pager. Its lifetime ends before descriptor release/handoff; actual ownership, quarantine and completion rules remain. This corrects the validator rather than disabling range checks or fabricating a device.

325 recording still returns1004 real READ_DONE completions and48000 zero samples. Calls/SMS user retry still fails. CloudGame LS registration returnedfalse/invalid on all12attempts, so direct copy alone is not reported as installation success. A private manual no-container configuration with an actual mobile-owned private home is prepared for326, matching its actual ad-hoc entitlements. No generated container identity or Apple signer is claimed.

Native Data logs include class2 content-protection refusals. These may affect individual file requests but do not prove the physical all-zero microphone's cause. Current Data is an unencrypted software-keybag development volume; do not blindly set MNT_CPROTECT or fabricate a key hierarchy. The physical recording failure remains separate from file-policy work.

A UUID/prologue-qualified native CommCenter CallModule REST reply observer preserves the original request/reply/action and records only BOOL/numeric result metadata. Recipient/message contents are omitted. This targets the real modern provider path missed by the legacy exported CT Dial RPC observation.

326 temporary-booted. CloudGame's actual manual-app directory was created and mobile LaunchServices registration returnedregistered1/valid1 on its first attempt at /Applications/CloudGame.app. Game launch itself was not yet observed. Physical recording still has1004 READ_DONE/48000 all-zero samples. Native user call entered REST, CallModule repliedhandledBOOL1, then its actual CS-selected call was rejected: CS Calls are blocked; internal main-slot call capabilities absent and IMS Voice registeredfalse despite physicalIMSA2. This establishes the next required server-side IMS integration, not a successful telephone call or a blanket unactivated primary card.

326's currentGPUtrace records1093submits and1093retirements, no hardwarefault. Cached pipeline/compute/sampler binds later failMadeBeforeRecovery.327 corrects another validator assumption: GPU-writable command streams can be patched/generated by earlier GPU work, so the CPU's earlier packet contents are not a valid executable snapshot. Their owned extents remain required; static packet-content validation is restricted to GPU-read-only command streams, matching Turnip's explicit read/write BO allocation split. Static malformed-header failures now record the actual header/location. No completed fence is invented and no hardware fault is ignored.327 compiles with27components/0unresolved bindings; actual behavior remains unqualified until boot.

327 installed659456 actual OS bytes after258MiB on-demand reads, preservingData/SystemOS/user manual app. Matching fresh source kernel/map/closure temporary Fastboot command succeeded. Native UI and complete wallpaper/blur stability remain unproven until current logs and observations establish them. Calls/SMS and microphone remain incomplete; no completion claim is made.
