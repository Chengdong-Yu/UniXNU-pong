# Native IMS client restoration488

This round continues the same libpong-ims18 item. The remaining CoreTelephony
and CSD client method replacements are removed. Original synchronous and
asynchronous getCallCapabilities replies, native setDelegate behavior, the
CSD client getter and native callCapabilitiesChanged callback now retain their
original consumer implementations in future source. The original APIs already
route queries and notifications through their native CoreTelephony service and
CSD queue; no new consumer shim or reply rewrite is needed at those boundaries.

Deleted native_ims18.c changed the native model's VoLTE-available bit using
kernel-display registration, voice and configuration properties. Deleted
native_ims_events18.h replaced delegate/getter/callback methods, associated
tracked clients, polled eight weak client slots every two seconds and directly
invoked CSD notifications. Its image qualification, timers, weak ownership,
model copies, state-bit packing, deferred installation and synthetic callback
origin disappear with those files. Their manifest and active tracked-source
entries are removed. The previous TU class-method retirement remains in force.

The future shared library recipe now compiles native_ims_server18.cpp alone,
with its existing C++/blocks/CoreFoundation/IOKit boundary. The unused client
C source and its Objective-C runtime link dependency are removed from that
recipe. The remaining server already has its own CommCenter-only constructor,
22G100 and image checks. The bootstrap IMS rule is reduced from seven processes
to CommCenter only: SpringBoard, Preferences, MobilePhone, callservicesd,
MobileSMS and imagent no longer load this IMS library under the current source
selection. The selected kernel matcher checks both executable-name length and
complete name bytes; later selected patches only enlarge its configuration
buffer. The new CommCenter rule therefore does not prefix-match client names.
The generic injection engine remains required by the three unfinished rules
and is not declared retired. Other unrelated injection items are not declared
retired by this change. The preparer still stages the one shared library for
its server use.

This restores existing native client behavior; it is not proof of complete
physical call capability or native service inputs. The remaining server still
patches original CommCenter/command-driver code and can affect what those
clients receive. The independent service still needs its full original six-field
query/notification, carrier/emergency/configured-data and sender identities,
complete call/media/events/SMS/data and coherent jobs/credentials/Mach-port/
exclusive-QMUX ownership. These remain the whole-item retirement conditions.
No corresponding caller-side state is fabricated in XNU or another service.

The shared libpong-ims18 filename must remain outside RETIRED_RUNTIME_NAMES
while those server changes remain. There is no separate frontend runtime file
or job to delete. Installed historical libraries and init are unchanged. A
later explicitly authorized full source build/update must replace the loader
selection and retire the entire shared library with its genuine server
replacement. No incremental deployment or partial-migration boot occurs.
The read-only native_ims_slot18 helper remains needed by the server, and kernel
IMS display properties still have that actual consumer; they are not falsely
declared orphaned here.

Focused audit records one remaining IMS patch-bearing source, no remaining
IMS client method-replacement targets, the same thirteen static server attach
expressions and seven callback-table rows. These are source expression counts,
not installed-hook counts. Full source audit verifies both deleted paths and
all retired frontend symbols, the C++-only recipe, exact CommCenter-only rule,
retained preparer/runtime boundary, helper consumer and remaining patch set.
Original native query/delegate/CSD ABI evidence stays private and is not executed.

There are26 own components,664 manifest paths, three injection rules and five
remaining patch-site files. No whole bootstrap rule is retired and the current
IMS item and full goal remain incomplete. All798 deleted uninstalled products
remain absent; there is no migration candidate. Current source is uncompiled/
unlinked and the independent service unactivated. Only source/ABI, AST/JSON/
TOML, manifest/reference and whitespace inspection runs. No tests, compiler/
linker/signing, native target/signature/hash execution, phone operation,
installation or boot runs. Finish all migration and obsolete-path audit before
building; installation/boot still require later explicit authorization. The two
explicitly requested Sheng native file-page corrections remain documented.
