# Microphone rail prerequisites and native adapter lifetime

Target: Pong SM8475/X65, native22G100 Darwin24 arm64e.

Services307 boots and its paired IORegistry queries succeed. Actual codec enumeration remains at stage11/device1/SoundWire1.7, but capture reports stage1/errorEIO/zero completions and zero samples. Its native input stream list is therefore empty; input was not falsely published. Physical IMS is still registered2 with voice2/SMS2 and LTE RSRP-86dBm, while user calls, signal display and recording remain unresolved.

The actual board regulator source is Nothing's drivers/regulator/rpmh-regulator.c, rather than the parallel generic qcom-rpmh-regulator implementation. Pong's bobc1 supported-mode list permits HPM; the PMIC5 BOB table maps that to PWM7. Microphone initialization now uses this actual supported mode and3296mV, and retries only pending real RPMh requests within20seconds. No successful vote is synthesized. Fine-grained native IORegistry state distinguishes command-db lookup, each rail command and the precise failed volatile codec register before any capture graph is published. Existing speakers remain independent.

The optional native signal and IMS-event adapters now retry installation for bounded20seconds after the base CoreTelephony model is ready, retaining idempotence. A late scoped policy snapshot records whether those adapters actually installed, how many real CSD clients were observed and how many physical transitions were dispatched. It also makes one original primary signal query; no phone number or message data is logged. This distinguishes an early class-lifetime miss from a separate native capability policy.

The complete308kernel and final native IMS/signal library compiled; fresh binding/closure reports27components and0unresolved. No system backup or automatic reboot timer is introduced. Actual device outcomes are recorded separately.

Installation committed446464actual OS bytes after235MiB on-demand reads. The final IMS/signal library was compiled after its final header changes and staged explicitly. The matching308kernel/ADT and runtime are used together; no full-system backup was made.
