# Native IMS transport notification421

The independent service now constructs original CTIMSRegistrationTransportInfo
objects for the reviewed baseband WWAN path. It implements the original transport
request and secure response envelope as well as imsRegistrationChanged:info:.
The notification uses the original mapped slot context and transport-info model;
the registration-status query remains a separate response type.

Original selected22G100 producers and native data-context names establish that
registration context and bearer transport are separate fields. Public IMSA
technology values also differ from the native context enum: WWAN is1 in QMI,
while the reviewed native baseband/cellular path is0/0. The mapping checks the
actual field; it does not cast a wire enum into a native enum. See the primary
[libqmi IMSA enum source](https://github.com/linux-mobile-broadband/libqmi/blob/main/src/libqmi-glib/qmi-enums-imsa.h).

This producer requires an owned channel, confirmed UIM/IMS subscriptions,
a fresh selected READY card/application and fresh explicit registration status
and technology. WLAN/IWLAN backend selection and limited-registration semantics
remain unsupported and return errors. Missing or expired observations never
become a successful false/zero registration. Host WLAN context cannot be inferred
from the physical bearer alone.

Each peer compares the actual supported transport state and suppresses duplicate
timestamps. A newly registered notification subscription receives its known
current observation. Outgoing native payload classes are explicitly admitted by
the peer NSXPC interface. If a previously delivered observation becomes unknown,
unsupported or stale, the peer connection is invalidated to withdraw that
observation; no invented deregistration event is sent. Unknown subscription
selectors still return ENOTSUP.

The transport query accepts only its original request class and correctly mapped
slot context, refreshes real UIM and IMS state, and constructs the original
response via its measured initializer. Native errors are preserved. The private
request inherits the same native subscription-private entitlement category as
the existing IMS status query; listener admission still requires the real spi
grant from the live peer audit token.

All six native components compile and the arm64e framework-linked library links
and signs. The listener remains unactivated; a service controller, coherent
ownership/routing, full subscription identity and remaining call/SMS/data/legacy
operations are still required. No existing process rule is retired by this
component change: five rules and eleven source patch-site files remain.

There was no device operation, installation, boot, SIM write, test suite,
benchmark, image verification/readback or full backup. Native behavior remains
device-unqualified. Deployment remains held after migration until later explicit
authorization.
