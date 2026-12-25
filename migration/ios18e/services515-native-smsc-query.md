# Native SMSC query515

This round continues only libpong-ims18.dylib. The independent service now
implements the original getSmscAddress:completion: selector from genuine WMS
input, preserving its original subscription-context and NSString/NSError reply.
This is a partial native SMS interface, not completed SMS or IMS retirement.
The source is uncompiled/unlinked/unactivated; no main, job, service ownership
handoff, native/modem request or installation is selected or executed.

The selected original CTXPCServiceSMSInterface has three query selectors.
Its SMSC reply is NSString/NSError. The original server's selector-entitlement
initializer places it in category3, mapped to the real fine-grained spi grant.
Our own NSXPC interface declares only this newly implemented SMS selector,
checks the selected original protocol ABI, and permits the original context
class and NSString reply. It does not add guessed request classes or send raw
PDUs under a native string/model selector. Unknown SMS methods remain unsupported.

Admission requires the actual NSXPC connection and live audit-token spi grant,
before the existing eight-per-peer queue quota. The guard is checked again on
the peer queue, propagated through the controller and WMS component to actual
IOABP submission, and checked after asynchronous work and at the final reply.
Peer invalidation immediately revokes the atomic admission lifetime. Neither
UID, PID, process name, another grant nor a peer-supplied dictionary replaces
this authority. Existing32-peer,16-instance/32-process WMS operation bounds
remain in force; no extra unbounded read queue or automatic polling was added.

The original QMI SMS command driver proves GetSmscAddress opcode34. Its successful
response selects SMSCInfo TLV1: three raw type characters, a one-byte digits
length, then exactly that many bytes. This is the same bounded schema used by
the primary WMS SMSC indication46. Our actual owned service5 client first checks
its real supported-message bitmap. The query has no storage index, message
mode, SetSmscAddress35, route, transfer subscription or acknowledgment. Zero
digit length is unavailable, not a fabricated default address. Raw type bytes
and digits stay separate and private; no logging or persistence is introduced.

The existing subscription binding remains an explicit reviewed WMS0/1 scalar.
Actual UIM refresh before the query and a new post-reply CardStatus confirm
the same selected application, card generation and channel. The real UIM
receipt dependency, operation epoch, incomplete-operation flag,15-second
deadline and live caller guard still run at the actual write. Real QMI errors,
duplicate/malformed TLVs and unsupported-message results remain errors.
An intervening WMS indication invalidates the observation. WMS output now
retains the oldest actual query/UIM receipt in sourceReceivedAt; startup alone
does not invent a read receipt. Errors withdraw all partial private outputs.

The original number path is significant: processSmscInfo passes the actual
digits to the native string constructor, rather than using the wire type
characters to invent an international prefix. The selected number parser
uses an initial plus, ASCII letter-to-keypad conversion, digits and the
reviewed #,* ,+,comma,semicolon,question-mark characters. Other ASCII separators
are discarded. Its full-number helper applies the reviewed international
011/+011 prefix handling. Our own bounded ASCII conversion follows these
facts, including genuine successful empty formatted strings after filtering.
It never guesses a country from the SIM or prepends plus merely from type145.
Embedded NUL/non-ASCII input fails explicitly rather than being silently
truncated or decoded with an unproven character set. No opaque CSIPhoneNumber
layout, private destructor, image-offset invocation or client object write is
used. The conversion is qualified to exact22G100; broader encoding behavior
and runtime/native-client qualification remain pending.

The handler validates the original native slot, then uses the controller's
real source. After WMS completion it samples the authoritative UIM owner again,
checks actual card/channel/current readiness and oldest age, formats the string
and rechecks authority. The oldest receipt passes privately to the peer and
is checked again after the final queue hop; it is not added to the native wire
reply or renewed from cached time. Native errors never carry private bytes.

A completed read also carries a private live read-authority function derived
from its actual WMS owner, epoch, indication revision, oldest receipt and original
controller/caller guard. It does not retain the completed-operation flag, which
would invalidate a successful result merely because reading finished. The
handler checks it before/after its card sample and passes it privately to the
peer, which invokes it again immediately before the original native reply.
Actual changed UIM/channel failure revokes authority before the owner queue
hop; actual matching WMS indications advance a nonwrapping atomic revision.
An old result cannot outlive Stop, explicit reopen, source change or real
caller revocation while waiting on the frontend queue. None of these private
functions or receipts is decoded from peers or added to the native wire model.

Final lifecycle review found that reconstructing the terminal WMS instance on
explicit reopen also requires synchronizing concurrent readers of its C++
shared_ptr. All concurrent controller reads now use atomic_load and successful
post-close replacement uses atomic_store. A request retains its exact WMS
owner; its captured controller epoch prevents an old request from crossing
reopen. The handler/listener retain a weak-controller source callback rather
than an obsolete WMS pointer. Stop remains terminal per WMS instance. Pending
AllocateCID, actual ReleaseCID and actual shared close must still complete
successfully before a replacement is created. Unknown ownership is quarantined.

The older CTMessageCenter inbox methods were also traced. They use separate
legacy XPC request names and native message IDs, then decode native message-body
objects. No evidence equates those IDs with a UIM/NV WMS storage index. That
shortcut was not added. Full inbox lifecycle, native secure message encoding,
send/receive/ACK/routes and ready-state/emergency text/notification policy remain
required. GetSmscAddress success does not imply any of those capabilities.
Carrier activation/CarrierID, GSMA parent/final layers, full calls/data/media
and coherent credentials/ports/exclusive QMUX ownership remain unfinished.

The focused and full source audits cover protocol/authorization evidence,
actual query/parser/receipt/guard chains, formatting source, atomic ownership,
future builder, manifest and old source/build/bootstrap/package/runtime paths.
Inventory is31 components,74 recursive code files and705 manifest paths with
none missing. New components contain no injection sites. Three old injection
rules and five patch-site files remain. The IMS item still has one patch-bearing
server source,13 static attach expressions,seven callback rows and zero original
client replacement targets. None of its five full retirement conditions is
complete and no old rule retires. All798 previously deleted products remain
absent; no current build candidate exists.

Only bounded source/ABI, AST/JSON/TOML, lexical, reference and whitespace
inspection ran. These are not C++ semantic, runtime, firmware, native-client or
hardware validation. No tests, MIG, compiler, linker, signing, original iOS
function or native/modem request, phone operation, installation or boot ran.
Raw original ABI dumps remain private. Full migration/obsolete-path audit must
precede building; installation and boot remain held until later explicit user
authorization. Other injection/hardware items and the two explicitly documented
Sheng page corrections remain in the full goal.
