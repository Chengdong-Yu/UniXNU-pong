# Native22G100 Internet context and actual Pong boot owner

275-277 actual hardware outcome: ONLINE0, NASregistered1, PSattached1,
49services and realDPM/WDA/IPAhandshakes ready. Native276globaldata preference
query returns type0/error0/enabled1, but noPDPfamilies or mobileIPtraffic.
CurrentABMBootFailedReason empty, matchedfirmwarepaths/all19members readable.

The official baseband guide documents a separate Internet-context guard
when the Qualcomm firmware owner supplies no Applepostponementticket.
Do not use Coachz21H461 offsets/UUID in native22G100. Inspect original
22G100CommCenter UUID28ea23c8cddb316b8aae718eff13b87a, nativePAC code and
virtualreferences. Its 160bytefunction atrelative0x9181d0 is referenced by
DataConnectionInternet andInternetProbe vtables; separate provisioning
and baseConnection overrides are different functions. It calls the same
activation-interface virtualslots392/440 as the documentedguard and sets
outputreason-2/blockedtrue on the ticket-only path; normalpath returnsfalse.

Attach only that exact160byte-qualifiedoverride through the existing
nativebootadapter, using a nativearm64e trampoline and untouchedPAC virtual
calls. Always callnativefirst. Only when it really returnsblocked/reason-2,
explicitrootownedPongpolicy ispresent and the physical PAS/SMP2P/QRTR/DMS
firmwareowner is currently ready, let native contextselection continue.
Restore the prior output objectbytes, just as originalallowedbranch leaves
that output untouched. No change to activationticket storage,certificate,
SIM/APN/carrier/readiness/error replies or WDS/PDP packets. ActualPS/WDS
andnetworkstack still own state; provisioning/basecontextguards remainnative.

Compileandstageonly libpong-baseband-boot18.dylib and explicitpolicy using
the exactworking275kernel/ADT. No newkernel or broadbinarypatch, nofullsystem
backup, nativeimagehash, syntheticnetworksuccess or reboottimer. Host/device
outcomes recorded separately after execution. Goal remainsactualmobileIP.

Host:finalnativebootadaptercompiled/signedwiththeexact160byteguardand
PACtrampoline. Policygatedonlycurrent22G100CommCentermainimage. Kernel
unchanged, packagecontentsunchanged, currentAPFSchanged-blockinstallrunning.

Deployment:454656actualOSbytesupdatedafter217MiBon-demandreads. Exact
275kernelandADTpreserved; Fastboot Sending2.767s/Booting10.175sOKAY.
Functionalnativecontext/WDSoutcomepending; no rebootaftercapture.

Actual278:USB/iOSrunand49modemservicesremainhealthy,NASregistered/PSattached
laterinobservation. NoInternetguardinvocationlogwasobservedinthepostboot
capture; its earlyattachmentlogmayprecedetheCDCreader. DoNOTclaimthat
ticketguardwastheactiveblockerwithoutanactualcall. PDPfamiliesandTXRX
remain0.279requestsoneactualcellular-onlyNetwork.frameworkpath,while
readingnativecapable/enabled/airplanepolicies, toexercisecontextselection
insteadofassumingidleinterfacesproveafailedWDStransaction.
