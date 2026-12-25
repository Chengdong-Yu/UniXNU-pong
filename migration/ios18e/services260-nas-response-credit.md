# Real QMI response consumption breaks the stalled NAS flow

259's actual NAS metrics:45 queued32/sent13/replied9 and4f queued8/sent6/
replied4. Both stop transmitting while the endpoint0:49 pending counter
stays10. Real QMI replies already exist; NAS GetSupportedMessages itself
returns physical InvalidQmiCommand71 so it cannot justify guessed service
capabilities. Native ABM's firmware path/boot-ready issue is crossed.

Preserve QRTR5/10 watermarks and real RESUME semantics. Add bounded
transaction receipts for actual accepted QMI requests. A physical response
matching local port, source node/port, transaction and message proves that
one original request was consumed; retire that one credit exactly once.
No timer, speculative request, synthesized reply or aggregate reset is a
credit. Flow epochs isolate replies from before actual RESUME; receipts
are cleared on RESUME, server removal, accepted client deletion and link
reset. If receipt slots are unavailable, ordinary real-RESUME behavior
remains. This is a receipt-backed extension for firmware that omits the
aggregate RESUME after servicing NAS requests, not a claim of registration.

Compile260, derive matching native bindings, stage only changed currentOS
blocks with native APFS write tracing and temporarily boot. Preserve
physicalSIM/IMEI/IPA/WAN, Data128 and all working functions. No system
backup, reboot timer or fabricated ONLINE/IP/packet results.
