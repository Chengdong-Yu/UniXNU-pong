# Native cellular transport foundation417

The remaining call adaptations still rewrite native capability, registration
and call models. They require a real service/protocol producer.417 begins the
previously permitted independent cellular service at the existing native
IOABP/QMUX boundary, with its own transport state and actual completions.

The new transport opens only an actually available, exclusively owned native
channel, allocates logical QMI clients through CTL and sends ordinary requests.
Responses match service/client/message/transaction and the active connection
generation. Frame/TLV extents and the real result field are checked; remote
errors, timeout and resource errors remain errors. A queued write does not
complete its request. There is no registration, SIM, identity or call result
fabrication and no original executable or method replacement.

The read path uses the original family's asynchronous ABI: three reference
words and one actual completion-length word. Buffer and notification-port
ownership continue until the real completion, including close/abort. One read
is outstanding per lease; unresolved old leases and pending wire transactions
have explicit bounds. Transaction IDs are not reused within an open connection.
The future service must reopen at idle and restore clients/subscriptions when
that finite transaction space is exhausted, and must bound incoming IPC work.
The library never resets hardware or introduces recovery/reboot timers.

The source compiles into an archive; the new framework-linked arm64e library
links and signs. These products are
not copied into a runtime stage, bootstrap rule or launch job. The native
CoreTelephony service frontend, state/event handlers, call/SMS/data operations
and deployment routing remain pending. No existing injection rule is retired
by this foundation: five rules and eleven patch-site files remain.

Original22G100 CoreTelephony connection setup selects its named NSXPC service
and its composed service/delegate protocols. Those native interfaces, rather
than injected client callbacks, are the next integration boundary. Generated
Apple ABI inspection data remains private. No original service port was bound
or changed on the phone.

Upstream was rechecked without changing any working tree or source pin:
[Sheng78796d8](https://github.com/UniXNU/UniXNU-sheng/commit/78796d8e78a5218971bf538dd16ed976def11450)
adds retained HID property reads; QcomBaseband remains the selecteddd0199c.
[AdrenoMetal13ff2fb](https://github.com/UniXNU/AdrenoMetal/commit/13ff2fb66e35f31cd3d49339d0432193326d8ce4)
and the translator's current source still leave the relevant full-family
runtime gaps open. No unsupported GPU family was advertised to bypass
CoreImage's default-device check.

The current416 kernel,412 complete protocol4 Metal bundle and remaining native
runtime inputs are retained. No installation, boot, phone interaction, test
suite, benchmark, image hash/readback or full backup was performed.
