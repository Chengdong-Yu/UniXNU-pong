# Root media publication and panic recovery

The recovered346 pstore identifies the startup regression: SystemOS reached its native APFS checkpoint, but the new pre-root UUID gate timed out. It withheld OS publication entirely and the original root matcher panicked at its deadline. The real failure was Failed to mount root device; new keyboard/call code had not run.

348 retains the independent physical publisher and SystemOS-first order, but publishes both actual block devices without gating OS on a completed SystemOS filesystem-volume publication. Block header/size, ownership and transport checks still apply. The existing native cache-mount flow verifies the actual SystemOS UUID and UFS ancestry after root is bound, at the real use boundary. No filesystem success is inferred from a block device, no substitute media is created, and the original fatal root failure remains.

At the user's explicit request the next boot uses pong_panic_rec1 and pong_capture_seconds0. The existing board recovery hook is prepared during ordinary power initialization. Only after the original panic report is saved does it mark the real PMIC/IMEM recovery target, wait five seconds and request the actual PSCI reset. It allocates no memory, waits on no filesystem and creates no worker on the panic path. Ordinary reboot/capture timers remain disabled. A successful boot stays running. Recovery arming/reset execution require actual device evidence; no intentional panic is generated for this trial.

The candidate includes347's exact native IP voice predicate and LTE3GPP formatter, plus346's InputUI glyph-path coverage and bounded transition timing. It preserves the user-confirmed344 GPU/runtime and current Data. Native kernel compilation passed; fresh bindings/boot and device qualification are separate. No full-system backup, comparison, benchmark or test suite was used.

## Device348 outcome

The updated OS committed770048 actual native APFS bytes after223MiB of on-demand reads; no full system copy was made. The matching native map contains27 components and zero missing symbols. Fastboot Sending/Booting completed; native USB, paired syslog, SpringBoard and the actual primary IMS model were observed. The assembled878-byte command enables panic-only REC recovery and disables ordinary capture/reboot timers. This successful boot provides no reset-execution evidence; no panic was deliberately triggered.

The authorized10001 trial returned real VOICE state4/type0/mode6, then states1/5/3 with type2/mode8. The physical modem reached CONVERSATION, while native Eureka still rejected the extended mode and created a second outgoing call as a different command-driver identity. Both native calls were subsequently removed after the user-interface hangup. Call audio is unqualified. The result does not establish working calls, SMS, microphone or receiver.

The user subsequently requested all interactive trials be manual. Automatic taps, swipes, launch requests and dialing are now disabled; only passive diagnostics continue. Keyboard preferences were retained. The native landscape PhonePad fallback warning was observed; it has not alone established a missing-resource root cause.
