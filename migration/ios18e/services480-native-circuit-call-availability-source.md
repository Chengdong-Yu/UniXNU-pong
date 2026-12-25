# Native circuit call-availability source480

This round continues the libpong-ims18 injection item. Actual circuit-domain
attachment now participates in the independent NAS snapshot lifecycle and a
private producer for the three ordinary calling-availability fields. Complete
CTCallCapabilities queries, notifications and injection retirement remain
unfinished.

Original22G100 CallController binds its slot-keyed reg_cs_attached property to
the actual registration model. That model publishes a map of native SimSlot
to bool; its ordinary slot update stores the observed attachment boolean.
The separate call-capability producer computes its CS-calling field from the
original device voice-policy scalar AND the disjunction of CS attachment and
IMS voice registration. Its result does not mean that a particular call,
carrier permission, emergency route or media operation will succeed.

The own source reads actual NAS ServingSystem CS attachment. The published
QMI schema distinguishes unknown0, attached1 and detached2. The implementation
uses these protocol facts and contains no copied libqmi implementation.
See the [libqmi enum definition](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/1.34.0/src/libqmi-glib/qmi-enums-nas.h).
Unknown or omitted attachment returns ENODATA; invalid values preserve an
error. Packet attachment, registration, signal and presentation identity do
not substitute for a circuit-domain observation.

Each actual successful serving observation derives a bounded
NasCircuitAttachment value with the actual NAS session, serving, card and
channel generations and original receipt. Unknown is separately recorded
from an explicit detached value. Failed serving queries and source expiry
withdraw the value; stop or malformed-indication shutdown clears it with the
existing whole-session lifecycle. Signal errors cannot turn CS attachment
into false or clear a valid independent attachment observation.

The private callAvailabilityState joins current UIM, IMS and NAS evidence.
It rejects failed serving sources, expired data, mismatched card/channel
generations or a changed UIM application. It rederives the attachment from
the same NAS bytes/metadata and checks it against the retained snapshot fact.
It retains the oldest relevant receipt and explicit IMS/NAS bindings and
physical slot. The owner still needs its separately reviewed native-slot
mapping; equal generations alone do not establish that mapping.

The original supportsVoiceCall scalar is referenced through its exact native
libTelephonyCapabilities export, with22G100/module/export provenance checks.
It remains the original device policy, distinct from physical modem support,
sender-identity capability, caller authorization or actual call readiness.
The source does not force that scalar or replace any original method.

The CS-calling predicate preserves three-valued evidence: false original
device policy proves false; true policy plus either observed CS attachment
or actual IMS voice registration proves true; observed detached plus no IMS
voice proves false. Otherwise the result remains unknown. Existing Wi-Fi and
VoLTE observations retain their separate actual IMS/bearer semantics. No
enabled-setting shortcut is introduced.

The combined producer is private partial evidence for the ongoing full native
capability integration. No new endpoint, client result, six-field capability
object, notification, job or modem/native-port handoff is selected. Remaining
emergency Wi-Fi/carrier/APN/data fields and TU sender identity, full calling,
media and coherent service ownership are still required before the IMS
injection item and its source/build/bootstrap/package/runtime paths can retire.
The other remaining injection items and kernel compatibility paths stay in
the complete migration scope.

Focused hook/reference and full source audits accompany this source change.
There are25 own components,657 manifest paths and three old injection rules/
eight patch-site files. No old rule is retired. All798 deleted uninstalled
products remain absent and there is no current candidate. Source is uncompiled,
unlinked and unactivated. Only source/ABI, AST/JSON/TOML, reference/manifest/
retirement and whitespace inspection runs. No tests, native target functions,
signature/hash checks, compiler/linker/signing, device operation, installation
or boot runs. Finish all migration and obsolete-path audit before building;
installation/boot remain held for later explicit authorization.
