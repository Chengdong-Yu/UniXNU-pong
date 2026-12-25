# Native VoLTE capability interface437

The original callservicesd reads CoreTelephony capability dictionaries and updates
its sender-identity capability state. Original CommCenter metadata identifies the
three direct query/set selectors and its native selector-entitlement initializer
assigns each to category3 spi. The additional request ACL entries concern other
selectors. This resolves the missing authority evidence from436 without changing
callservicesd or another original process.

The independent listener now exports the reviewed original
context:getCapability:completion:, context:canSetCapability:completion: and
context:setCapability:enabled:info:completion: selectors. Native secure class
sets, exact BOOL/dictionary/error reply shapes, original slot-context validation,
32-peer/8-request admission and live audit-backed spi checks apply. Only the
original VoLTE capability value is accepted. The exported native symbol
kCTCapabilityAgent contains the string kCTCapabilityVoLTE; these are not separate
invented capabilities.

The setting query reads actual physical voice configuration with UIM validation.
It returns the native kCTCapabilityStatus boolean. Read success alone does not
prove write support. canSet returns ENODATA while that evidence is unknown, and
the status dictionary omits the unknown kCTCapabilityCanSet field. A true CanSet
requires an actual setting ACK and an observed requested voice-bit transition in
a newly submitted physical query for the same card/session, with45-second freshness.
An already observed requested value completes without another write or new
support claim. An actual write attempt clears prior evidence. No support opcode or firmware bitmap is
guessed. Account provisioning, carrier URLs and emergency policy remain absent.

Original ordinary callservicesd VoLTE setting passes nil info. The new handler
accepts nil/empty info, preserves the original explicit enabled intent and rejects
nonempty provisioning/account options. It invokes the guarded actual voice
setting from436 with global registration absent. Peer invalidation immediately
revokes atomic write admission; authorization is rechecked through prerequisite
work and immediately before driver submission. A real ACK plus matching physical
readback and current UIM observation supplies completion. No registration enable,
optimistic state update or automatic mutation retry is added.

The original context:capabilitiesChanged: notification now carries its original
subscription context and VoLTE capability dictionary. The producer uses coherent
actual IMS/UIM snapshots and positive fresh write evidence. It coalesces actual
state changes, rechecks spi and sends no unknown-as-false capability. During an
explicit pending setting it retains the last observed value; it never substitutes
the requested value. Final publication reports new observed state or withdraws
a formerly informed connection on unknown/expired evidence. This prevents the
temporary withdrawal of configuration during a write from canceling the same
authorized request.

The native six-field CTCallCapabilities model and broader sender-identity state
still need actual carrier/emergency/multicall and other policy inputs. This change
does not construct them with default false fields or retire the existing TU
capability hook prematurely. Full call/audio, public/error events, subscription
identity, remaining cellular/hardware interfaces and coherent service ownership
are unfinished. Five old injection rules and eleven patch-site source files
remain; no old adapter is retired at this stage.

As requested, current source remains uncompiled. Only selected native ABI/source
inspection, metadata parsing and whitespace inspection ran. No compiler, linker,
signing, tests, device operation, native port takeover, installation or boot ran.
All798 deleted uninstalled products remain absent, with no current migration
candidate. Complete all source migration and obsolete-path audit before building;
installation and boot remain held until later explicit user authorization.
