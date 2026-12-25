# services334: prevent a retired BO from clearing its reused live slot

The333 real USB wake/gesture trial reproduced a compositor device loss. KMD's actual wire input had buffer index2, handle0, IOVA0x16367000 and1252bytes. Its typed input/mapping validator correctly refused it with BadArgument. This is a resource-publication defect, not evidence that a hardware fault completed successfully.

Darwin's BO retirement can move a native allocation into its cache while still under retire->lock. The destructor used to unlock and then memset the sparse `tu_bo` slot. An allocating thread could pop the same native allocation from the cache, obtain its same handle-indexed sparse slot, initialize the live BO, and then have that live handle/IOVA erased by the destructor. The process connection/VA/fence leases do not prevent this distinct CPU race.

The destructor now clears the sparse slot under the same cache lock, before any getter can publish a new BO there. It performs no BO accesses after unlocking. Actual fences, kernel frees, CPU mapping leases, uncertain-DMA quarantine, native error propagation and Vulkan failure behavior remain unchanged. Shader upload/recording checks from330/331 remain as independent guards.

332 captured no GPU loss and a450-frame/5002ms real presentation interval, but333 subsequently reproduced the zero-handle loss during wake. Neither earlier interval nor host compilation proved the freeze fixed.333's scanout pipeline preparation now completes before the first frame waiter, removing one avoidable first-frame compilation dependency.

334 retains the compiled332 kernel and333 frontend/runtime and replaces only native Mesa plus a private on-request screen-inspection helper. No call/app tests run while GPU stability is the user's priority. The only permitted later dial trial is the user's explicit10001 destination. No full-system capture, Data reset, image hash/readback comparison, automatic reboot timer, fake DMA/fence or user media publication is performed.

Device qualification is pending the334 installation and repeated actual screen wake/unlock/Control Center/brightness interactions. The broader phone/SMS/app-launch goal remains incomplete.
