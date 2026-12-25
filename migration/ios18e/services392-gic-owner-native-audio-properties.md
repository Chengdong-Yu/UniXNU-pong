# GIC source ownership and native audio properties392

391 actually returns REC through a real kernel panic:
ArmCpu IRQ drain did not quiesce, after the Pong-only256-iteration limit.
This is distinct from390's allocation-site lock and387's message-buffer
lock.391 still opens the standard HAL/native IOAudio2 client and performs
the real19.2MHz handoff. User reports remain silent speaker/intermittent
physical Power; those functions are not claimed recovered.

392 follows UniXNU ArmCpu/Sheng's normal pending-ID drain until the GIC
returns a spurious ID. The Pong generic dispatcher previously masked every
SPI before the owner callback then unconditionally reenabled it after EOI.
That can undo an IOInterruptEventSource's own disable and repeatedly deliver
a level source before its worker clears it. Source clearing and explicit
mask/reenable now stay with the registered device callback, matching the
upstream contract. Actual bad/unowned interrupt handling and genuine kernel
panic recovery remain. No hardware completion or event is invented.

The standard HAL's own bounded error log contains factory/initialize0,
then native device-global queries siso/drte rejected as UnknownProperty.
Inspection of the original22G100 ASDAudioDevice consumer confirms four-byte
results: siso calls supportsIsolatedIO; drte calls wantsDisplayRouting.
392 reports both false: the native Pong PCM ring has no Exclaves-isolated
endpoint or display audio route. This supplies the actual limitation at
the standard HAL interface without changing native audio client methods,
callbacks or code. Optional unknown properties still return genuine errors.
This observed interface gap is concrete, but audible output remains a
separate device qualification.

The standard native IOAudio2 transport, real DSP/TFA9873 ownership and
microphone qualification gate remain. Native power process hooks retired
390 stay deleted.391's exact physical Wi-Fi naming contract and8ms
missed-edge Power recheck stay selected. The remaining Wi-Fi configuration
helper and in-process cellular compatibility are still pending genuine
native service/protocol replacements; no full migration success is claimed.

No automatic UI interaction, full OS/Data backup, Data reset or USB-failure
restart. Only a matching on-demand changed-block update may precede the
new temporary boot. Host compile/map/boot results and actual hardware
observations are recorded separately.

References: UniXNU ArmCpu interrupt/spiDispatch implementation and selected
22G100 AudioServerDriver ASDAudioDevice native property consumer; official
USB, network, power and baseband porting guides.

Host result: the full392 source kernel and standard arm64e HAL compile;
fresh native closure contains31components and0 unresolved imports. The HAL
also forwards stream-active to the real native IOAudio2 selector and commits
volume state only after the native scalar control succeeds. No extra native
client injection or callback replacement is introduced. Device results follow
the matching boot/install, without inferring sound from these build results.
