# services317: current upstream runtime, native GPU connection and receiver

Target: actual PongSM8475/A730/WCD938x/TFA9873, native iPhone17,2 iOS18.6.2/22G100
Darwin24, arm64e, native4KiB. User reports316freezes just after boot;315calls still
end immediately, with signal bars now working. Preserve actual signal/SIM/WAN,
physical buttons and native app-launch fixes.

## Source updates

Core main13d0779 is contained in local merge02a0023; GPUsourcepins031f35c(A740)
andc135133(AdrenoMetal) were refreshed. Sheng fast-forwarded from2d4b58b to
e893717, preserving dirty unrelated driver submodules. metal2vulkan production
compiler/runtime updated555b13d5->9fb81756(development), including current tiled
texture copies, queue waiting counts, per-type small-heap budgets and source cache
fingerprint input. Port currentAdrenoMetal runtime patches structurally: historical
0040applies185hunks across59files, with11changed-context hunks adapted to the
current per-type memory budgets, texture plane ABI and newer cache versions.
Never regress currentcacheversions to the oldpatch's2017/2022; native policy has
its own version value. Compilerbuildsupport remains the originalsource version.

Reuse actualTurnip-on-calling-thread pipeline compilation with the upstream
small-stack fallback. Retain current processVAallocator,128IB command-buffer cuts,
IR3fragmentconstantbudget and A730gmem,nocb/sysmem browser policy. CurrentSheng's
A740governor rest/wakeboost fix is reviewed source; Pong's explicitly requested
actual900MHz/maxbandwidth lock remains. NoA740register/firmware or dual-ring claim.

## Actual freeze evidence and structural fix

316savedtrace contains617submits and617retirements, with no visible unretired job,
but displayrequests81/84did not complete. Runtime then refuses oldpipelines,
encoders and samplers asMadeBeforeRecovery. A second real lifetime error exists
in the nativeDarwinKMD: allVkDevices share dw.conn, yet everyphysicaldevice probe
opens and overwrites it, and anydevice finish closes it. Runtimegeneration recovery
and temporarydevices can therefore invalidate still-live buffers andpipelines.

Give enumeration and everyVkDevice their own serializedreference to one actual
processconnection. Do not reopen/replacetheconnection while anotherleaseexists;
onlythelastleaseclosesit. Trackwhetherdevice_initacquiredalease, includingfailed
creationpaths, so cleanupcannot releaseanotherdevice's reference. Retirethatdevice's
BOcache/queuedrecords usingrealcompletion; uncertainrecords retainhandles/IOVAs and
are quarantined ratherthan recycled. ResettheVAfree-index onlyafteractualfinal
IOServiceClose. Nativehardwarefaults stillfail; no fabricated recovery/fence.

Bracket only actual writtenIOSurfaces asGPUwriters, leavingread-onlytextureinput
outofthedisplaywriterlock. Completion stillrequiresrealruntimecompletion andcache
acquire. Originalfault/errorhandlinganduncertainDMAmappings remainauthoritative.
This is a sourcefix; actualpostbootstabilitymuststillbeobserved.

## Native microphone and receiver

Physicalcapture previously returned104READ_DONE/4800samples, allzero. A physical
replycancontain1ms(48samples), so100completedrepliesdoesnotmeanonefullsecond.
Followtheanalogsettlingdelay300ms, thenqualifyatleast48000actualsamples plus100
matchedcompletions beforeacceptingnonzeroPCM. Nativecapture/stop/boundschecks stay.
Exposeactualpeak/nonzerocount; noPCMlog or fabricatedmicrophone.

AddnativeIOAudio2ReceiverUID withdocumentedreceiverterminal'rspk', backed byactual
leftTFA9873address0x34/factoryreceiverprofile overexistingtertiaryMI2S. CoreAudio
StartIOrequestsarealworkerroute, whichdrainsoldDMA/stopsamplifiers before applying
factoryvolatileprofile. Rightampremainsoff onreceiver. Speakerandreceiverengine
ownershipisexclusive; eachhasitsownnativeHALring, andreceiverdownmixesactualstereo
PCMtomono. NoMTP/OTP/calibrationwriteorclaimedcallaudio. NativecallRPC/SMSresults
stayoriginal; actualcall/SMSandacousticrecordingstillrequiredevice/useroutcomes.

Hostsourcecompilationandactualdeviceoutcomes arerecordedseparately. No tests,
benchmarks,imageverification,fullsystembackup,automaticreboottimerorPR/push.

Host final317kernel, runtime9fb81756, nativefrontend, PACcallbackrewrite and
nativeTurnipcompiled. FreshPACclosurecontains27components and0unresolvedtargets.
Installed43692032OSbytes after232MiB uniqueon-demandreads. Data/SystemOS preserved;
no fullsystembackup. Actualdeviceoutcomes remainseparate fromthesehostresults.
