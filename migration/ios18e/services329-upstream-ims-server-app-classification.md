# services329: native IMS server model, upstream GPU runtime and application classification

Target: Pong SM8475/A730, iPhone17,2 / iOS18.6.2 /22G100 / arm64e, native4K.

## Actual failures

The latest CloudGame report terminates with EXC_GUARD / SET_EXCEPTION_BEHAVIOR while its crash handler calls task_set_exception_ports. The development AMFI classified every ad hoc program as a platform binary. An ordinary team-qualified application consequently received platform-only Mach exception hardening. The new classification reads its actual embedded application/team entitlements, keeps explicit platform applications in the existing policy, and classifies matching third-party applications as development programs. It does not disable Mach exception guards for system programs or grant the application exception-port privileges.

A real failed phone attempt was accepted by the native REST handler but rejected inside CommCenter: CS calls blocked, no capabilities for slot one, and IMS voice not registered. Existing CT/CSD client adapters did not populate the server's internal model. The new exact22G100 adapter resolves the primary PersonalityID using the original subscriber-registry helper, reads physical IMSA registration/voice and a fresh LTE measurement, then invokes the original IMS state parser and CallController change consumer on the existing native query path. It preserves other subscriptions, unknown supplementary services, native carrier/bearer/dial errors and ownership. It stores no borrowed CallController pointer for later dispatch. Re-entrant queries retain native execution.

Current327 GPU snapshots completed all1028 submits, yet the runtime later refused cached objects as MadeBeforeRecovery. No current hardware fault was captured. A first-loss reporter now records the actual original Mesa/Vulkan error before recovery obscures it; it preserves the error and does not reset or falsely complete work. This is distinct from older324 hardware faults and older backboardd crashes.

## Upstream integration

- UniXNU main: 2bbb39dcee0cada3b04e41f0256d678e80667c5b, merged into local core285d770.
- AdrenoMetal: 51b7003f9c05ec46f0aa4ed7e9bb47f8db893c04; tile pipeline/pass/dispatch/binding ABI adapted to Pong's asynchronous encoder.
- metal2vulkan development: 43d2308170769c5e0051d045f0e3efc4c94f7118. Current source fingerprinting, exit-guard ordering, texture recycler lifetime fixes, recorded compute dispatches and fill-queue policy retained.
- Mesa: upstream sharing compiled shaders across pipeline caches and sweeping retired BOs on cache misses, including opportunistic completion sweeps. Cache hits no longer scan every retired fence.

Pong retains independent32bit GPU VAs, actual fences and DMA quarantine, native connection leases and A730 command framing. Concurrent binning stays board-gated. Tile entry points use the real runtime; this port does not advertise an unqualified Apple4 family or silently enable unsupported hardware.

## Host compilation

Full native arm64e kernel, fresh27-component closure with zero unresolved symbols, native IMS adapter, on-device bootstrap, Mesa, Metal frontend and Rust release runtime compile. Rust runtime release took12m41s, followed by PAC callback rewriting and native signing. Compilation is not device qualification.

No full-system backup/capture, user-data reset, native installation_proxy, automatic reboot timer, automated call/SMS or user media publication is part of this candidate. The private existing CloudGame registration helper requests one explicit launch after startup, with execution outcome recorded separately.

## Device result

Pending installation and actual329 observation. Calls, SMS, microphone recording, all display recovery paths and CloudGame execution remain unqualified until their actual results are observed.

## services330/331 follow-up

329 froze after KMD refused a nested IB below the active VA window with BadArgument; the original Vulkan loss was now visible. 330's original pstore shows multiple producer-side IBs with address0/count50, and others below the window. These are actual producer words, not inferred GPU execution. No phone dial was automatically performed. A native Phone launch request returned0, but that does not prove an active rendered UI.

330 adds an exact original IMS-state event wrapper in addition to the lazy server query; the pstore confirms both hooks attached. Its physical modem was OFFLINE/not IMS registered in the captured interval; the adapter does not claim voice availability for that state.

331 retains the330 kernel/boot and IMS adapter and changes Mesa recording: null/out-of-window driver-generated IBs set the command buffer's real recording error, which vkEndCommandBuffer returns. They are not submitted and not reported completed. This isolates a malformed recording from the entire Vulkan device; it is not proof that the invalid state's producer or all freezes are fixed. Additional shader upload allocation failures now propagate with proper resource retirement.

The user explicitly authorized a normal10001 call trial through USB UI input. The bounded `ui tap X Y` transport uses the actual native digitizer queue and does not bypass screen-off/lock policy. No unspecified destination or emergency number is authorized.

## GPU-first steering

The user requested concentrating on the GPU until the UI no longer freezes. Calls/SMS/application launch trials are deferred. 332 stages a private no-op trial helper in place of the earlier one-shot Phone-launch helper; the installed user application and Data remain. Explicit host power/swipe/tap transport is available for later manual UI trials only; no automatic input or call runs.

## services332 actual display and services333 preparation

332 pstore captured no Vulkan loss or CP/SMMU fault, and after explicit USB power/gesture input the real presenter completed450 frames in5002ms (89/s), with zero abandoned swaps in that window. This is a bounded real UI interval, not proof of all workflows or a benchmark. The first display offer crossed its2s scheduling deadline and later completed; another long no-update interval remains. Backlight ActiveOn and original SpringBoard main-queue snapshots progressed.

333 moves opaque scanout pipeline/library preparation before the first frame-wait request, so compilation does not claim a display offer while the CPU presenter could still serve it. Real DMA completion and uncertain-ownership retention are unchanged. A private local USB-requested read-only UI capture helper supports actual screen inspection; it does not issue GPU work, hashes, pixel comparisons or calls, and is excluded from public source. Original bounded trace snapshots are retained. Phone/app launch trials stay deferred under the GPU-first user steering.
