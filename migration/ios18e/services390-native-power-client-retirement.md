# Native power consumer retirement390

The physical battery driver already follows Sheng's IOPMPowerSource path:
actual PMIC GLINK values, coherent stale/error handling, updateStatus and
native powerd notifications.390 deletes the old SpringBoard internal-battery
method replacement and PowerUISmartChargeManager external-power replacement.
PowerUIAgent is removed from both selected kernel injection target lists;
its canonical/cache launch environment is also cleaned before boot. Native
powerd/PowerUI/SpringBoard consumer code remains original for this hardware.
Other unrelated functional adapters remain explicitly pending migration.

UI/bootstrap rebuilds succeed.390 reuses unchanged389 kernel and its fresh
31-component,0-unresolved native bindings. The first generated packing fails
with host ENOSPC before any phone write; that failed output and obsolete
packing copies are retired, then the new boot-fixed output succeeds. No
system/Data backup is made. The on-demand update commits1830912 OS bytes,
reading268MiB; Data and SystemOS are preserved.

Actual390 starts the standard HAL, performs the selected native CoreAudio
19.2MHz handoff and opens IOAudio2 successfully. Its owned lifecycle log
records factory/initialize success, but no StartIO. The user reports silent
speaker and intermittent Power. This excludes a missing HAL/provider open
as the only audio cause; native device-routing acceptance remains to inspect.
The microphone fails its actual graph start and stays unpublished.

Actual390 later panics on vm_allocation_sites_lock. The waiter is a native
CommCenter IOABP read/write mapping through IOMemoryDescriptor/IOMemoryTag;
the owner is in OSKext::kextForAddress. It is distinct from the earlier log
message-buffer lock and the corrected IOLogv import. Original fatal handling
and lock timeouts are retained; no voice, audio or network result is faked.
