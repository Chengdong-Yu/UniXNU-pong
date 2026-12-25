# Native IMS state and request handler418

The independent cellular components now bind actual IMS/IMSA logical clients,
register physical state indications and query registration, service status and
configuration over the native channel. These messages follow the public
[libqmi IMSA schema](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/data/qmi-service-imsa.json)
and
[IMS settings schema](https://raw.githubusercontent.com/linux-mobile-broadband/libqmi/main/data/qmi-service-ims.json).
The caller must supply the actual wire binding; native CT slot numbering is
not inferred to be the same value.

Transport setup and observed radio state are distinct. Successful client/bind/
subscription operations establish only their resources. State fields remain
optional, and unavailable/malformed/failed data does not become a successful
false or zero. A stopped channel withdraws every field. State expires45seconds
after its actual transport receipt. A changed registration or technology
withdraws prior service status, and delayed query replies cannot overwrite
newer indications. A refresh establishes registration before querying services,
with bounded coalesced waiters. Native remote errors remain errors.

An explicit settings operation can request only the selected VoLTE and IMS
enable TLVs. Its actual ACK triggers physical re-query; request values are
never copied into observed enabled/registered state. There is no automatic
setting operation. Native frontend authorization and settings policy remain
required before selecting this component in a service.

A new own request handler implements the original22G100 IMS request/response
boundary. It uses the original request context and original secure-coding
response class, returning registration booleans only when their required
physical values are known and fresh. Unknown state, wrong subscription,
unsupported requests and actual QMI failures return errors. This creates the
independent server's own response; it does not intercept a client result,
replace a method, clear a client error or call an original code trampoline.

The transport now carries the channel generation and receive timestamp into
its consumers. A late indication/failure from an earlier connection cannot be
assigned the next session's generation merely because it arrived late on a
queue. Read buffers still live through their real native completion.

All three components compile into the archive, and the framework-linked
arm64e library links and signs. No listener, port or launch job is selected;
no device is opened by this build. The actual native subscription producer,
SIM/card invalidation, client authorization/notification routing, legacy call
protocol and full call/SMS/data handlers remain pending. Five injection rules
and eleven source patch-site files therefore still remain. No existing adapter
is declared replaced by this source foundation alone.

The current416 kernel and complete412 protocol4 Metal bundle remain retained.
There was no installation, boot, user Data or SIM write, phone interaction,
test suite, benchmark, image hash/readback or full backup. Native device and
original client behavior remain unqualified during the deployment hold.
