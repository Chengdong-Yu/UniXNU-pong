# services335: bounded nested-IB traversal without a breadth worklist overflow

After the334 cache-publication repair, opening the user's cloud game and Control Center froze the compositor. The actual334 pstore/335 USB capture identifies the next cause: parent0x30b6c000, word1531, packet70bf8003, target0x30b7c000,575dwords, an existing mapping1507 within the0x20000000..0xffffffff user aperture. The preflight simultaneously had128 pending entries. Its combined condition returned BadArgument for worklist exhaustion, even though the target and its owned extent were valid. Mesa then correctly propagated that rejected native submission as device loss. The earlier zero-handle publication race is independent and remains fixed.

The preflight now walks each top-level command stream depth first, holding one frame per nested level. Completed verified ranges are memoized so repeated render calls do not fill a breadth worklist. Every fetched command range still requires a readable actual mapping, full extent and current user aperture. A cycle, excessive nesting, malformed packet or total header-work budget still refuses the submission before CP execution. GPU-written command contents retain their distinct dynamic-validation treatment; no SMMU/fence/ownership result is fabricated.

Host full native335 kernel compiled, with fresh PAC map/27-component closure and matching candidate namespace. Installation and device results remain separate. The active goal also includes native calls and microphone recording; both remain incomplete. Source review continues against actual Nothing WCD938x/SoundWire/LPASS and native22G100 CommCenter ABI; all-zero capture is not published as a working microphone.

Only current on-demand OS blocks are updated. No full-system backup, Data reset, benchmark, image comparison or automatic reboot timer is added. The user authorizes10001 through explicit USB UI input, but that trial requires a working display first.

## services336 performance and native call support

The user explicitly confirms sustained severe Control Center latency, so a captured blur/header image is not treated as a transition or a successful UI result. The preflight's address-to-BO and command-view lookup still linearly scanned every mapping (up to16384), repeatedly for each IB in a pass.336 uses the VM's existing ordered IOVA index and binary range lookup, retaining full extent/read permission checks. Memoization now requires the exact command extent so a shorter IB cannot borrow a longer packet parse.

The user also explicitly requests telephony support declarations. The exact22G100 TelephonyUtilities adapter declares physical Pong QMI telephony/VoLTE support in Phone/CSD and the existing selected CT consumers. Enabled/available still come from actual IMSA configuration/registration/service results, and original dial/send errors remain. Native server IMS model integration stays separate from UI support declarations. No connected call is inferred.
