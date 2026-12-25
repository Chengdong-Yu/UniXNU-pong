# Retire port-only diagnostic collectors

Remove standalone boot/USB capture, payload probe, root-compression audit,
install-readiness inspection and firmware-verification scripts. Remove the
boot snapshot and UI observer sources, GPU collector, build inputs, runtime
injection and launch-job packaging references together.

The on-demand OS updater removes only the obsolete root-owned port binaries
and GPU collector job, including its entry in the launchd cache. It preserves
Apple logging, normal USB services, recovery, hardware error handling and
bounded panic snapshots. Build/install and source dependency CI remain.

No user media, firmware or generated diagnostics are published. This change
does not claim that microphone capture or modem voice media is working.
