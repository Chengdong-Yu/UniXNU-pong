# Native cellular HTTP qualification

Services286 has actual completed WAN TX2737/RX28701, no driver drops,
ONLINE radio, NAS registration and PS attachment. The modem remains up
with 49 QRTR services. These observations qualify bidirectional DMA,
QMAP deaggregation and `ifnet_input`; they do not alone qualify Internet.

The previous one-shot Network.framework request expired after 12 seconds,
immediately before native WDS activated IPv4/IPv6. Its initial address
snapshot preceded PDP establishment; it is not current evidence of
missing addresses. Waiting for an address before starting the request
would also be wrong: the native request can itself establish the PDP.

Give the explicitly authorized cellular-only connection a separate
60-second establishment budget, then allow 12 seconds for its real HTTP
response. Keep the native user data/airplane policies, Wi-Fi exclusion,
exclusive root-owned receipt and one-attempt limit. Log an actual parsed
HTTP status and byte count without logging response or subscriber data.
The helper's entire native-call budget is bounded to 110 seconds.
Timeouts and failure remain failures.

Reuse the exact working services286 kernel, ADT and runtime policies;
install only the rebuilt helper through ownership-enabled native APFS
write tracking. No full-system capture, backup, image comparison,
benchmark or automatic reboot timer. Host compilation succeeded;
deployment and application results are recorded after execution.

Satellite capability is actually false; Siri preferences and Dynamic
Island capability are enabled. Apple Intelligence execution remains
unqualified: a capability does not supply an ANE backend or native model
assets. User confirmation of uncached Safari over Wi-Fi-off cellular is
pending and must not be invented.

## Actual device result

The ownership-enabled native update committed 417,792 changed OS bytes
from 217 MiB of on-demand reads. No full system capture or Data modification.
The exact services286 image booted successfully (Fastboot send 2.755 s,
boot 10.176 s); services287 replaces only the native helper.

Actual native `pdp_ip0`: IPv4=1, IPv6=3, non-link-local IPv6=2, UP=1.
The required-cellular Network.framework connection reached ready with
cellular=1, path satisfied, no error. Its real example.com response was
311 bytes, parsed HTTP 200, receive error 0. Both connection and response
waits completed successfully. This qualifies actual application-layer
cellular Internet, independently of Wi-Fi. Native unit0 retained both
families with completed TX952/RX1858 and drop0 in the first capture.
The modem retained 49 services; no captured physical fatal.

Early native registration was RegisteredHome; signal display remained
0/4 and the early phone-number query was empty. These presentation issues
are separate from the proven HTTP path and are not fabricated as fixed.
The user uncached Safari confirmation is still pending. Satellite=0 and
DynamicIsland=1 were queried again; Apple Intelligence execution remains
unqualified. The phone remains running without a reboot timer.

Three scheduled USB captures completed successfully. The last snapshot
retains WAN ready1/error0 and dual-family unit0, TX980/RX1885, drop0.
No modem fatal was captured. Native USB remains available. No reboot
was requested after the trial; the phone is left running for the user.
