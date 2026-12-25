#400 native AFC file-root lease and adapter retirement

## Native boundary

The current afcd process still received libpong-afc18.dylib through bootstrap.
It translated com.apple.afc.root into a public read/write file lease for two
caller-owned directories.400 moves that class into the existing vnode-backed
kernel lease provider. Only the actual native afcd process with mobile501
credentials, file resource type0 and flags0 may use this class. The retained
vnode must resolve to the actual Media or CrashReporter directory, be a
directory and have owner501. The original vnode_authorize read/write/search
checks, retained-vnode token ownership, expiry, consumption and release remain.
It neither creates an Apple token nor adds filesystem privileges. Other
native file-resource classes and unsupported-class errors remain unchanged.

Delete both afc_compat18.c and afc_services18.py. Remove the bootstrap injection
rule before the next boot, retire the installed root-owned library and only
its old owned AFC log redirects in the native launch job/cache. Original
/usr/libexec/afcd, mobile owner, pairing, TLS, AFC wire format and native
sandbox consumer remain. No userspace fallback is retained. Ordinary pairing,
AFC start and read-directory completion must be qualified on the device.

## Audio and modem evidence retained

399 currently reaches real LTE Registration1/PSAttach1, IMS registration2,
voice2/SMS2 and native configuration acknowledged1; no addressed data-transfer
or call-audio claim follows. The full kernel radio repair and identity/native
USB path remain.400 does not cycle or force radio states.

Speaker remains unavailable. Selected native MediaExperience uses the same
public CoreAudio getter, confirmed by following its shared-cache branch stub
to AudioObjectGetPropertyData. It is not a different private query namespace.
Native VirtualAudio vain property represents its actual initialization state;
400 does not force it or write plugin state. Bounded actual-OS load-command
reads confirm original VirtualAudio UUID1e3863a16a0d3a85b6c5d1f7185b0105 and
BuiltinAudioPlugin UUID54a0bb3629f33cac9a4fa9027a81c0fa match the selected
22G100 restore. No stale binary is replaced on this evidence. Continue actual
native initialization/driver discovery and real hardware routing.

## Host and device results

Full400 kernel, static bootstrap and fresh31-component native closure with0
unresolved dependencies compile. Matching temporary boot image assembles.
Current-OS changed-block installation and actual native AFC device results
are recorded after completion. No tests, benchmark, image verification,
full-system backup, Data reset, UI automation, dial or SMS is performed.
