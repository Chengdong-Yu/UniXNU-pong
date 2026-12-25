# Native IMS serving data mode

The authorized340 UI10001 call reached InitializingMedia, then the native
libIPTelephony AP IMS stack reported uninitialized and immediately
disconnected. No physical VOICE Dial request/rejection was observed.
The modem's IMSA registration does not initialize Apple's AP SIP stack.
A functioning voice backend and real call events/audio remain required.

Native22G100 CallController NR predicates inspect std::map node+72.
The exact native Registration deserializer stores transportType at value+12
and dataMode at value+16. The physical adapter had populated14/16 only in
transportType and left dataMode unknown.341 additionally populates
dataMode from the actual, fresh registered NAS serving-system radio list,
and retains the original parser/consumer, slot identity and real errors.
A static ABI assertion preserves dataMode's offset.

Runtime compilation completed.341 installed573440 changed OS bytes with230MiB on-demand reads and no backup. Native USB, original unlock and the actual Phone keypad with10001 were observed; the340 startup PAC crash did not recur. Call outcome remains separate.
Microphone capture remains physically unqualified (all-zero PCM);
no input or receiver/call success is declared.

## Device result

341's authorized10001 UI attempt now logs native VoNR selection and
Is Device IMS registered over NR=true. The earlier incorrectCS label and
NR=false are crossed. It still ends at InitializingMedia: libIPTelephony
reports its own AP IMS stack uninitialized. No connected call or acoustic
audio is inferred. The remaining integration is between original call
control and the modem's actual IMS/VOICE backend, not another UI capability
flag or fabricated SIM/radio result.

The public build-pong-metal18e report now records object preparation,
frontend and PAC boundary compilation, link, mandatory PAC rewrite and
signing in actual order, so a frontend relink cannot be reconstructed from
an incomplete link-only report. Existing build behavior is preserved.
