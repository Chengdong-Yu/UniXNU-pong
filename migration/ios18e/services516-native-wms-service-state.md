# Native WMS service state516

This round continues only libpong-ims18.dylib. The independent backend now reads
actual WMS service state and exposes it through the controller's explicit own
read API. It is a prerequisite for the complete original native SMS readiness
policy. No original getSmsReadyState Boolean or notification is manufactured
from client binding, protocol support, an ACK or one WMS state bit. Full SMS and
the IMS item remain incomplete; no old injection rule retires.

Original inspection corrected the next implementation boundary. The original
getSmsReadyState query reads a retained composite Boolean. Its producer has
separate private-network, IMS and baseband/encoder paths. The SMS controller's
field called BB activated in this path comes from matching the actual selected
SMS encoder against the WMS service state. It is not an Apple activation record
and must not be supplied by the legacy kernel activationFrame readiness flags.
An unknown encoder or mismatching3GPP/3GPP2 service yields not-ready in that
specific native predicate. Completing the broader carrier/activation work is
still required elsewhere; this finding does not qualify any other activation
or personality state.

The selected original QMI SMS driver establishes GetServiceReadyStatus5c with
an empty request. Its reply uses status TLV11 and optional indication-registered
TLV10, each exactly one byte. Original string-table entries identify status0
as none,1 as3GPP,2 as3GPP2 and3 as both. These are not a guessed u32 bitmap or
the final native SMS Boolean. Original5d indication uses the same status parser.
Our source retains all actual raw status values. Values beyond0..3 remain
unknown to family predicates; they are not coerced to none or false. Present
zero is distinct from a missing status. The optional registered flag remains
unknown when absent, false/true only for actual0/1. Other raw registration
values are retained with unknown Boolean meaning; malformed extents are errors.
The original registration enum formatter independently confirms0disabled,
1enabled and other values unknown. That reply flag is not proof that our
service subscribed to anything.

NativeWmsSession::serviceReady uses the existing owned WMS5 client, explicit
reviewed WMS binding, real supported-message query and mandatory supplied live
authorization. It sends only the empty5c query. No5d registration/handler, route,
SMS receive ACK, send, setter, startup query or automatic timer was added.
All reads now use an explicit internal action-to-message switch, rejecting
unexpected actions rather than treating them as a different message type.

The same actual UIM refresh before and new CardStatus after the read confirm
the selected application/card/channel. Actual UIM receipt dependency, operation
epoch, completed-operation check,15-second absolute deadline and live controller/
caller guard remain at IOABP submission. Actual successful matched result/frame
receipt is retained. Missing status returns ENODATA, real QMI errors are kept,
and malformed bytes remain errors. Result receipt is the oldest real UIM/read
observation; an actual indication or owner/card/channel/authority withdrawal
revokes the retained private read authority. Partial service-state output is
cleared with every other private result on error.

The original physical state is available through the controller's explicit
readSmsServiceStateWithAuthorization API. It uses the same pre-queue16-instance/
32-process admission, actual atomic WMS owner retention and immutable controller
ticket as the existing storage/SMSC reads. No native IPC caller can supply an
internal action, service state, subscription conversion or authority function.
The interface returns raw state and optional registration, with reviewed
threeGpp/threeGpp2 predicates for the known enum values. Those predicates describe
physical family support only, not current native encoder selection, private
network policy, IMS readiness, message delivery or full SMS readiness.

The already connected original SMSC query remains intact. Its actual query,
formatter, UIM/source authority, original SPI3 grant and final native reply
checks remain part of the focused/full audit. The service-state read does not
silently become a new prerequisite for a valid SMSC/storage query. Terminal
WMS Stop, pending AllocateCID and actual ReleaseCID/shared-close ownership rules
are preserved. No native endpoint, job, partial QMUX takeover or deployment was
activated.

Complete native SMS readiness still requires the actual selected encoder and
private-network/IMS policy, source refresh and matching native notification
semantics. Full native inbox/message IDs/models, send/receive/ACK/routes, all
call/carrier/emergency/data/media functions and coherent credentials/Mach ports/
exclusive QMUX ownership remain required. Existing independent source components
are partial interfaces, not proof of a completed native service replacement.
The two user-prioritized Sheng page corrections and other injection/hardware
items remain in the full goal.

Focused and full source audits check native query/reply/enum evidence, actual
action/request/parser/controller/receipt/authority chains, prior SMSC and call
contracts, and all old source/build/bootstrap/package/runtime selections.
Inventory is31 components,74 recursive code files,706 manifest paths with none
missing, zero new component injection sites, three old rules and five patch-site
files. The IMS item retains one server patch source,13 static attach expressions,
seven callback rows and zero original client replacement targets. None of its
five complete retirement conditions is met. All798 deleted products remain
absent, and no current migration build candidate exists.

Only bounded source/ABI, AST/JSON/TOML, lexical, reference and whitespace
inspection ran. Source remains uncompiled/unlinked/unactivated and runtime
unqualified; no C++ semantic/native-client/firmware/hardware validation is
claimed. No tests, MIG, compiler, linker, signing, original iOS function,
native/modem request, phone operation, installation or boot ran. Original ABI
dumps stay private. Full migration/obsolete-path audit precedes building;
installation and boot remain held until later explicit user authorization.
