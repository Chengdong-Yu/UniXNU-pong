# IMS primary binding and native brightness telemetry crash

Preserve the user-confirmed cellular button/number and qualified real WAN.
The active target remains22G100 arm64e/PAC on Pong SM8475, native4KiB.

## Exact observed UI restart

Services291 backboardd PID49 aborted after294s. SpringBoard was then
terminated by RunningBoard explicitly for backboardd respawn; it was not
an independent SpringBoard signal crash. A GPU surface had not completed
within500ms shortly before the exit; no captured CP/SMMU fatal establishes
that timeout as the root cause.

Actual corresponding report backboardd-2026-11-11-190502.ips faults on
com.apple.CoreBrightness.SliderCommitTelemetry. Its exception is
NSInvalidArgumentException: __NSCFNumber does not recognize objectForKey:.
The native CoreBrightness fillEntry:withTimestamp:slider:apce:andTrackedState:
reads DisplayBrightness as a dictionary and then NitsPhysical/AuroraFactor/
EDRHeadroom. Pong's current native brightness state is a scalar, not an
Apple panel photometry dictionary. An earlier report at10:21 has the same
exception/stack, so this is not inferred from one nearby GPU timeout.

Install a narrow native22G100 guard at the actual optional
logAfterUserBrightnessCommitWithTimestamp:slider:apce:andTrackedState:
entry (CoreBrightness UUID6a9f2674fade347f9fb26f21bac1e86e, relative0xf7538).
Qualify method/TrackedState ABI, exact image and the original
_displayContainer ivar/type/offset. Query the real property. If it is not
an actual dictionary, omit only this optional telemetry report. Real
brightness writes, native curves, control-center slider and fatal handlers
are preserved. If a valid native dictionary exists, call the original
telemetry method. No nits/calibration/AAB values or successful hardware
measurements are synthesized, and no global selector handling is changed.

## IMS and system aperture follow-up

Require actual primary-subscription Bind ACK on the independent IMS
settings and IMSA control points before status queries. Preserve returned
QMI errors per request. Publish only actual registration/service values;
limited registration3 remains distinct from fully registered2. The native
VoLTE preference is enabled but support/voice availability are not yet
qualified. Do not label preference enablement as a working VoLTE call.

For Dynamic Island, keep native main-display lookup first; if it has no
controller, use only the actual embedded scene's already-created native
controller. Do not create fake content, select external displays, force
screen-on or alter the physical input path. Native scene/controller/
geometry is observed after boot before declaring rendering operational.

Host292 full arm64e source kernel compiled successfully. Fresh native PAC
closure has27 components and0 unresolved targets. UI/USB/helper compiled
and signed. Only the current native OS's changed blocks will be written;
no system backup, Data reset, benchmark, PR/push or automatic reboot timer.
Actual deployment and device results follow below.
