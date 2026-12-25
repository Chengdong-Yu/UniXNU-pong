# Pong native USB

## macOS 27.3 kernel console

The macOS profile selects `PongUsbCdc.cpp`, the standalone CDC ACM
transport adapted from Pong's previously exercised USB console. DarwinBoot
provides a reserved 32 KiB DMA range below 4 GiB and records whether the
firmware controller released ownership. The kernel driver reuses Pong's
eUSB2/NXP power sequence and the shared Apps SMMU lock. The DWC3 wrapper
selects UTMI for the high-speed-only controller. When firmware cannot
classify the port, the driver allows a two-second device session to receive
a host bus reset. A session with no reset returns to hardware connection
detection. Disconnect clears the override after a qualified session.

`pong_usb=1` starts the console worker. It sends a bounded buffer of XNU
console output after the host asserts DTR. With `pong_usb_reboot` enabled
by default, the worker also accepts `help`, `reboot rec` and
`reboot fastboot` as newline-terminated commands. The reboot worker uses
XNU's quick shutdown with filesystem sync, then selects the requested PMIC
and IMEM reboot mode and issues the board's PSCI reset. `pong_usb_reboot=0`
disables these commands. USB enumeration and log delivery have been
observed on Pong.

`pong_usb_keyboard=1` enables serial keyboard input for a test boot. After
the native HID event driver attaches, `keyboard` returns its readiness
and `key MMUU` sends one key press and release. `MM` is the modifier byte
and `UU` is the keyboard usage, both in lowercase hexadecimal. The console
reports acceptance without echoing the keys. This is a separate HID device
from the touchscreen and physical buttons.

On Linux, `python3 scripts/pong-cdc-keyboard.py /sys/bus/usb/devices/<port>
--check` checks the selected Pong console. With the login field focused,
run the same script with `--enter` to enter text via a hidden prompt and
press Return. The script maps printable US ASCII to HID positions. Close
any other reader of the CDC terminal while using the script.
The Linux console monitor supports `--watch --auto` with a private host
credential file. It waits for `loginwindow`, the `SecurityAgent` render
context and a successful panel transfer. It checks the keyboard transport
before sending the spaced key reports. It pulses DTR and retries the
readiness check if the first probe receives no response. The
`login claim` command limits automated input to one attempt for a running
kernel, including after a USB reconnect. The monitor reports desktop launch
separately from HID acceptance. Automatic login requires the phone to
reach the login window with the Linux console connected.

The panic-to-Recovery path can snapshot the last 256 KiB of this log
independently of USB enumeration. It takes a single nonblocking attempt
to acquire the log and leaves the panic path free to reset if a writer
already owns it.

## macOS USB host integration

`scripts/build-pong-macos-usb-host.py` builds the Pong USB host provider
against Sheng's `26C5035r` `AppleUSBXHCI` ABI. The provider supplies the Pong
xHCI register window and GIC INTID 165. Apple's host stack owns device
enumeration and transfers. The adapter uses the controller's split 64-bit
register accesses.

The macOS profile links both USB archives and enables `pong_usb_host=1`
and `pong_adsp=2`. Set `PONG_ADSP_FIRMWARE` or `pong_build.adsp_firmware`
in `local.toml` to Pong's own signed `adsp.mbn` or the directory holding
`adsp.mdt` and its numbered segments. The
builder puts the compressed file in the kernel-only boot device tree.
Pong's PAS1 loader authenticates it before starting the ADSP.

`PongUsbUcsi.cpp` reads the actual Type-C partner on
`PMIC_RTR_ADSP_APPS`. It enables basic notifications and reads the PPM
capabilities before enabling connector notifications. It handles completion
indications and polls connector status as a fallback. A confirmed USB downstream role stops the CDC
controller and drains its event DMA before switching DWC3 to Host. The
role worker waits for the IOKit root power domain to reach On before this
handoff. The board checks the USB power domain, clocks and Pong's own NXP repeater at
handoff. The PMIC retains ownership of VBUS. The adapter uses the UCSI
power role independently of the data role when reporting the awake USB 2.0
bus current budget to the native Apple host driver. The shared SID 0
identity mapping covers XNU-owned DRAM and the loader's
dedicated console DMA reservation. Returning to Device requires
synchronous native controller removal and xHCI halt confirmation.
The native controller's first-match callback sets up power management and
registers the controller's own power states. The Pong adapter calls the same
routine after a successful start if the matching callback has yet to run.
Only one caller performs the registration for each controller instance.
The board provider registers an off/on power domain below IOPMrootDomain.
The provider presents the verified board supply to the native controller
as its PM parent. The xHCI controller explicitly registers for its own
power-change notifications before registering the native state table.
AppleUSBHostController uses its power-change completion to create the
root ports. The console records the native port creation result and both PM
registrations, native power transitions, xHCI interrupts, port status and
ring registers. It records interrupt mask transitions and checks whether
the reported ring addresses resolve in the SID 0 identity map. The board
acquires its NXP I²C state before Host even when
DarwinBoot retained an initialized PHY.
The role switch applies Pong's stock eUSB2 Host sleep threshold and
CM-L1 policy. DWC_usb31 revisions from 1.70a also add one UTMI cycle
between packets and disable lower-layer retries of USB 2.0 NAKs.
The adapter restores the Device register values when CDC takes over.
After the Device controller and its DMA stop, the board checks the
inherited AP-owned PM8350C GPIO7 configuration and pulses the NXP
repeater's reset line. If that path is unavailable, it issues the NXP
software reset and checks whether the repeater responds in automatic mode.
The check allows the target to release the I²C bus during reset. The
board restores the device-tree tuning, selects DWC3 Host and reinitializes
the SM8475 eUSB2 PHY before xHCI starts. The trace
samples the repeater role and link state alongside the root-port registers.
It reports the most recent Host session when the CDC console reconnects.
The Host path keeps DWC3 USB2 PHY auto-suspend and sleep signalling off.
The bounded transfer log records EP0 state, DMA dequeue, completion codes
and SID 0 coverage. It also samples the first live GET_DESCRIPTOR setup,
data and status TRBs and the corresponding port link state.
If the USB 2.0 root port is in U3 with an EP0 control transfer pending,
the board starts USB 2.0 Resume on the native controller's work loop.
The worker waits outside that loop for at least 20 ms before requesting U0,
even if the original endpoint has since retired. It resolves ring links with
their cycle transitions and rings the original slot's endpoint doorbell only
if the same dequeue is still active. This includes control transfers for
devices downstream of a hub.

## Darwin24 device mode

Pong SM8475 DWC3/eUSB2 device-mode integration follows UniXNU/QcomDwc3:
`PongUsbXdci` derives from the selected OS's real `AppleUSBXDCI`.
`IOUSBDeviceFamily`, `AppleUSBDeviceMux`, configd and native lockdownd own
USB requests, configurations, endpoints, Mux and pairing/TLS behavior.

The board supplies the actual0x0a600000 controller/0x0a60c000 native window,
INTID165, SID0, 19.2MHz eUSB2 program, NXP repeater0x4f and its real RPMh
rails. Shared QUP0 SE5 and SMMU operations retain their independent board
locks. No SM8550 PHY table, SID0x40 or38.4MHz sequence is used.

`PongUsbIdentityDma.h` implements the native controller's cache-coherent
stage1 identity-map contract over the actual loader-owned XNU RAM banks.
Full aligned regions use1GiB/2MiB blocks; boundary pages use4KiB mappings.
Firmware carveouts and MMIO are not included. Page tables have boot lifetime
and remain retained if hardware retirement is uncertain. Firmware device
and event DMA are halted before SID0 changes.

The register-map and parameter-field offsets are derived from the selected
22G100 native code. All273 inherited arm64e signed slots match before
binding; runtime parent size is checked again before class publication.
The controller is limited to the previously implemented480Mbps USB2 path.
Host mode, USB3 and new unimplemented endpoints are not advertised.

`pong_usb=1` starts the native provider. Actual PMIC session values trigger
native power requests and publish `AppleUSBCableType` through IOKit resource
matching on attachment. The obsolete
Pong CDC/protocol stack, kernel Mux socket bridge and userspace usb-mux
program have been removed before the first native candidate boot.

`pong_restart_rec=1` lets explicit native OS restart requests select Pong
REC through the board platform reset path. There is no automatic reboot
timer. Passive host observation uses the stock paired syslog/diagnostics
services when native USB works; no custom console interface remains.

Build with `scripts/build-pong-usb18e.py` through the native board aggregate.
31-component kernel closure, actual native driver attachment, host USB
configuration, pairing and data services require separate device evidence.
A successful compiler/linker result is not proof of USB operation. The
remaining general software identity adapter is tracked in the separate
identity migration area and is not a Mux/protocol implementation.

The 22G100 controller selects the original `Configuration-standardBringup`
personality from `IOUSBDeviceFamily`. `IOUSBDeviceConfigurator` supplies the
`AppleUSBMux` configuration. The board observes the original on-bus
transition or a successful native `SetDeviceDescription` before handling
cable changes through the gated `goOnBus(bool)` path. The cable worker
retries once a second while native configuration is pending.

395 retires the forced standardBringup property and duplicated configuration
personality. The native provider now supplies configuration-string
standardMuxOnly as UniXNU/QcomDwc3 does, and original configd owns the device
description. The native software profile chip/board/security-domain IDs come
from the selected D84 build manifest; actual board serial metadata is a local
input. No donor device identity or Apple attestation/certificate is generated.
Earlier393 has genuine paired TLS, diagnostics and AFC evidence, but its USB
platform-UUID descriptor and native placeholder UID still prevent ordinary
Finder compatibility.395 configuration/identity qualification is separate.
