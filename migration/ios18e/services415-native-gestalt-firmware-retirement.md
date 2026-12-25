# Native MobileGestalt firmware query415

Remove the remaining MGCopyAnswer entry trampoline, dyld interposition and
firmware/number question overlays. Delete their two headers and manifest
entries, the unused MobileGestalt link dependency and identity compile flags.
MobileGestaltHelper no longer has any injection target. The historically named
libpong-usb18 still contains satellite capability modifications; it is not a
fully retired runtime library.

Original22G100 MobileGestalt resolves the native CoreTelephony firmware API.
That API sends a radio-module property request to CommCenter, whose original
handler reads its real command-driver firmware version. The original QMI
radio driver constructs DMS GetBasebandFWVersion message0x23 and consumes its
matched response. Existing Pong QMUX transport forwards that actual DMS
exchange. No client image modification is required to introduce this API,
and no registry-to-client answer model replaces it in XNU.

The old overlay also accepted PhoneNumber/MSISDN and BasebandVersion strings
which are absent from the inspected original question descriptors. Unknown
questions now retain original MG behavior. The separate native CoreTelephony
number adaptation remains pending; this retirement does not claim it solved.
Real modem readiness, native IPC failures and unavailable results remain
visible instead of being replaced by an earlier kernel-property value.

The reduced satellite-only library and initializer compile and sign for
arm64e22G100. Existing414 UI/configuration and412 kernel/complete protocol4
Metal bundle remain current. Five bootstrap rules remain, with twelve source
files containing patch sites. All remaining satellite, health, BBU/context/RFS,
IMS/call/signal, CT number and Settings icon modifications still require work.

This is native ABI/source inspection and host compilation. Existing captured
boots show the original QMI firmware query and a real baseband response, but
the current source combination and Settings firmware display are not device
qualified. No install, boot, image verification, test suite, full backup or
interactive phone operation was performed.
