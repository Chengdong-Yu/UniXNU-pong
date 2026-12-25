# Native signal query and events427

The independent service now produces original CTSignalStrengthInfo objects for
the reviewed native signal request/response and signalStrengthChanged:info:
notification. Queries and events share one producer. It uses the actual bound
NAS observation, fresh selected READY UIM state, exact card/channel/serving
generations, explicit registered serving RAT and valid measured RSRP. Missing,
expired, unsupported or ambiguous state remains an error.

Signal normalization requires an explicit caller-supplied policy with four
strictly increasing thresholds for each supported RAT. Both arrays are validated
within their measurement ranges. The producer provides the reviewed
[AOSP LTE defaults](https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/telephony/java/android/telephony/CellSignalStrengthLte.java)
and [NR defaults](https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/telephony/java/android/telephony/CellSignalStrengthNr.java)
for explicit configuration, and no controller selects them implicitly. These
are normalization choices, not claims about an existing carrier's calibration.
Zero bars can result from a real valid weak measurement; unknown input is never
converted to zero. A controller cannot initialize with an invalid policy.

The producer creates its own original native secure-coding object and fills the
reviewed NSNumber bars, displayBars and maxDisplayBars properties. It does not
copy or replace another process's query result. Native extended protocol metadata
confirms that the signal notification takes the original slot context and this
signal model; it does not take the raw measurements or IMS transport model.

The controller now feeds its actual NAS observer into the bounded listener,
alongside independent UIM and IMS observations. NAS generation floors clear and
withdraw old state during restart. Merged publication revisions continue to reject
delayed older delivery. Peers suppress unchanged normalized values, replay known
current state when subscribing, and use the original notification selector and
secure payload classes. If a delivered observation becomes unknown or stale, the
connection is invalidated to withdraw it. No invented zero-strength or
deregistration event is sent.

Connection acceptance admits peers with either reviewed fine-grained grant.
Each request is restricted to its exact original request class and obtains its
required category from the original native implementation. Private category3
requires the live spi grant; public signal category8 requires the distinct live
public-signal-strength grant. The signal request's public argument is type-checked
before native category evaluation. A public signal grant alone cannot read
subscriptions, registration, raw measurements or IMS state. Existing notification
registration still requires spi; public notification policy and full public
subscription/context setup are not inferred by this change.

Request admission remains bounded before queueing, and connection, observation
and lifetime rules remain enforced. C++17 atomics in Objective-C objects now use
explicit initialization, including the peer admission counter. Constructor
failure can destroy the controller without accessing an uninitialized atomic.

All eleven components compile, and the framework-linked arm64e library links
and signs. There is no selected signal policy or board mapping in a main program
or launch job. No controller/listener activation, native service-port handoff,
runtime package, installation, boot or device action ran. Full descriptor and
personality identity, multiple serving-RAT selection, carrier policy inputs and
remaining cellular operations still require integration and qualification.

Five original injection rules and eleven patch-site source files remain. The
old signal injector stays in that inventory until the complete native service
handoff and remaining replacements exist; this component is not a claim that
native phone clients already use the new service. No tests, benchmarks, image
verification/readback or full backup ran. The full migration goal remains active
and deployment remains held until later explicit authorization.
