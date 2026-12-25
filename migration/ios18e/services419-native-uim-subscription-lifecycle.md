# Native UIM and slot subscription lifecycle419

The independent service components now read actual UIM card/application status
before starting IMS binding or refreshing IMS state. The parser validates the
whole variable card/application record, its bounds, enumerations and primary GW
selection. It follows the public
[UIM CardStatus schema](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/data/qmi-service-uim.json)
and
[UIM state/event definitions](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/src/libqmi-glib/qmi-enums-uim.h).
Missing data stays unknown; a locked, absent, illegal or unselected application
cannot become READY by allocation or another service's success.

The session allocates its own real UIM client and confirms the actual card-event
registration mask. It then queries status and admits IMS setup only for a
present, selected SIM/USIM application reporting READY. Every IMS refresh first
re-reads card status. A changed card/application state or selection ends the old
session, revokes its state and fails outstanding work. Newer card indications
supersede older in-flight status reads. No PIN, SIM write, provisioning session
selection, persistent setting or hardware reset is issued. The future service
lifecycle must handle reopening after a real change.

Original22G100 CT supports a slot subscription context through initWithSlot:.
That initializer calls the original slot-to-UUID compatibility API. The new own
subscription handler uses this original factory, with explicit physical/native
slot mapping supplied by the future service configuration. Presence and good
state come from fresh UIM evidence. It builds the original subscription-info
object and leaves its original array filtering intact. Inspection confirmed
subscriptionsInUse and subscriptionsValid are arrays; neither is a boolean flag.

This is a native slot compatibility identity, not an ICCID, IMSI or a generated
existing personality identity. Full card identity, phone-number records, labels,
other-slot personalities, actual modem binding mapping and service routing are
not inferred from it. Unknown state and mismatched contexts return errors.
IMS responses now also require fresh actual card readiness.

All four components compile into the archive, and the framework-linked arm64e
library links and signs. No listener or launch job is selected, and no device
operation ran. Existing five injection rules and eleven patch-site files still
remain: a component library alone does not replace the installed service.
Authorization, native notifications, complete call/SMS/data and legacy call
protocols, and the other outstanding UI/satellite/health/boot paths remain open.

No installation, boot, user Data or SIM write, phone interaction, test suite,
benchmark, image verification/readback or full backup was performed. The current
416 kernel and complete412 protocol4 Metal bundle remain retained. Device and
original client integration remain unqualified during the deployment hold.
