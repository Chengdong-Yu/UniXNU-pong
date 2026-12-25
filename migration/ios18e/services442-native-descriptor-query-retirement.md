# Native public descriptors and cellular query retirement442

Original native clients obtain service descriptors through a public base method,
then issue separately authorized requests. The selected CommCenter initializer
assigns ping, getDescriptorsForDomain:completion: and the notification-registration
envelope to category1. Subscription information itself remains spi3. Supported
signal, IMS, subscription and capability notifications each have their own spi3
entry. A public connection is therefore distinct from a private query/event grant.

The independent listener now admits that original base-method boundary, still
bounded by32 connections and8 outstanding requests per peer. Ping uses actual
IPC liveness only. getDescriptorsForDomain supports the original telephone domain1;
other domains return its native EINVAL. It refreshes actual UIM subscription
information and converts all mapped native slot contexts through the original
CTServiceDescriptor.descriptorWithSubscriptionContext: factory, then returns the
original CTServiceDescriptorContainer. The original producer uses all subscription
contexts rather than the presence/good-filtered arrays. A descriptor can address a
mapped slot with an absent or locked SIM; it claims no SIM readiness or radio
availability. No ICCID, IMSI, phone number, label or subscriber personality is
generated or exposed by that public operation. Actual UIM errors remain errors.

Private methods retain their exact live audit-backed grant. IMS, identity and
signal-envelope read replies now also recheck peer revocation and the request's
grant after asynchronous work, before returning private values. Notification
registration uses the native public envelope; every implemented nonempty event
selection still requires the original spi3 at admission and queue execution. An
empty replacement can withdraw events without regaining a revoked private grant.
Unknown notification families remain errors. Public signal-strength authority
does not become a private notification or IMS/identity grant.

The real independent NAS signal producer and IMS registration/transport/settings
producers already construct original secure response models and notifications
from matched current modem/UIM state. This stage removes their obsolete client
substitutions: the entire native_signal18.h fallback and SystemStatus method
replacement, synchronous/asynchronous IMS registration replacements, VoLTE
capability query replacements and the CSD capability-dictionary callback/poll
rewrites. Registry-to-client model copying and delayed signal installation are
gone. Settings support/registration does not get a second injected result path.

The matching orphaned kernel display bridge is also removed: PongSignalWire,
PongPrimaryRadioSignal/PongPrimaryLTESignal publication, the dedicated ten-second
GetSignalInfo status request and the NAS multiplexer sample-copy side effects.
Actual original NAS request/reply/indication routing and its ownership checks
remain. The existing independent NAS client consumes those real native messages
directly and is responsible for signal observation/freshness. The native modem
boot/serving-system/internal VOICE consumers keep their separate real lifecycle
inputs. No userspace signal model is moved into XNU or duplicated there.

The remaining combined adapter still modifies CTCallCapabilities and the native
call-controller/TelephonyUtilities paths. Its call-capability observer/poll remains
until the complete original carrier/emergency/availability model is implemented.
That work is not retired or hidden by the removal of the separate signal and
query paths. There remain three injection rules and eight source files containing
patch sites; the shared libpong-ims18 runtime is still required by its remaining
source and must be rebuilt from the final migration source before any deployment.

| Runtime | Remaining source files with patch sites |
| --- | --- |
| libpong-ui18 | native_icon_scale18.c |
| libpong-baseband-boot18 | baseband_boot18.c, baseband_context18.h, baseband_rfs18.h |
| libpong-ims18 | native_ims18.c, native_ims_events18.h, native_ims_server18.cpp, native_call_policy18.h |

This is source migration progress. The independent service's coherent main,
launch, native Mach ports, credentials and exclusive-QMUX handoff are unselected.
The installed402 does not acquire the new service from these edits. Native-client,
hardware and media behavior remain unqualified. Full call/carrier/emergency,
audio/media, SMS/data, complete events/lifecycle/personality/capability inputs,
actual Apple2 Metal features, BBU/context/RFS and all obsolete-path retirement
remain within the full unfinished goal.

Only bounded local native ABI/source inspection, metadata parsing and whitespace/
selection inspection run in this stage. No compiler, linker, signing, tests,
image verification, device operation, installation or boot runs. The798 deleted
uninstalled products remain absent. Finish all migration source and full-scope
obsolete-path audit before building; installation and boot remain held until
later explicit user authorization even after that build.
