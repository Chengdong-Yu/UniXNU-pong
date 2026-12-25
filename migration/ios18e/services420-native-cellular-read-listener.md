# Native cellular read listener420

The independent service library now includes a native NSXPC listener for the
reviewed CoreTelephony read methods: ping, subscription info, the implemented
IMS request envelope and notification registration. Its own exported interface
uses the original selector and reply ABI while listing only implemented methods.
Other methods are rejected at the interface boundary; unsupported notification
selectors return an error rather than a successful subscription to no producer.

Connection acceptance and request admission query the live peer entitlement
through original Foundation's audit-token interface. The selected native IMS
subscription-private request requires category3; original CommCenter names this
fine-grained category spi. This component requires that actual signed grant.
It does not infer authorization from a PID, process name, UID or a supplied
dictionary. Current read-only scope is explicit; other native permission
categories and operations remain to be implemented separately.

The listener caps connections at32 and admits no more than eight queued or
in-flight requests per connection. Admission occurs before queue submission.
Invalidation releases peers and cancels their replies. Snapshot notifications
coalesce per peer and use only actual subscription lifecycle transitions. Native
queue/port activation is not treated as modem or client integration success.

Original22G100 Foundation includes the privileged listener initializer with its
measured ABI even though the public SDK marks it unavailable to applications.
This own system-service component calls that original SPI after ABI and build
checks. It does not patch availability, install a method or change another
process. Building the library neither calls that initializer nor binds a port.

Two native no-argument notifications are implemented: subscriptionInfoDidChange
and activeSubscriptionsDidChange. Extended native protocol metadata established
that imsRegistrationChanged instead requires CTIMSRegistrationTransportInfo.
The query's CTIMSRegistrationStatus is a different secure-coding model and is
not sent under that selector. Correct IMS transport info, broader notifications
and full call/SMS/data/legacy operations remain pending.

All five components compile, and the framework-linked arm64e library links and
signs. No listener activation, executable controller or launch/service routing
change ran. Five existing injection rules and eleven source patch-site files
remain. This read-listener component is progress toward the permitted service;
it is not evidence that the original cellular clients have been replaced.

The current416 kernel, original runtime inputs and complete412 protocol4 Metal
bundle remain retained. There was no installation, boot, phone action, user Data
or SIM write, test suite, benchmark, image hash/readback or full backup. Native
service/client behavior and connection policy remain device-unqualified.
