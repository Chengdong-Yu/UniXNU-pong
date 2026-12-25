# services530: unchanged lower OS and owned SystemOS upper payload

After the audited source retirement and UniXNU worktree integration, host image
preparation exposed an unsupported resize operation for the original OS image.
The original OS copy therefore retains its exact filesystem/content/geometry.
Owned `/pong` inputs and standard HAL/Metal additions belong to the ordinary
SystemOS upper volume already supplied by the genuine read-only root union.
The preparer explicitly rejects the lower OS as a runtime destination. The old
lower-OS on-demand update entry point is retired rather than installing masked
or conflicting files. Native OS jobs, launchd and resources remain unchanged.

The SystemOS copier now accepts only a fresh independent ordinary sparsebundle
and an owned read-only original22G100 source. Legacy in-place materialization and
raw-output conversion entry points are removed. It retains original logical file
contents and inode ownership/modes, with no job/cache/resource/Apple-file edits.
The clean installer binds the selected SystemOS payload image and unchanged OS
copy to the new actual Data and completed boot metadata.

A new128,000,000,000-byte Data filesystem has been created on the host with its
actual native UUID recorded privately. The initial size-unit error was caught
before any device access; that unused candidate was deleted and recreated using
hdiutil's actual512-byte-block unit. Mandatory exact length/4KiB APFS checks then
passed. The old deployment/kernel UUID records disagreed; neither old UUID is
reused as the new filesystem identity. The phone's old Data is still untouched.

Own bootstrap, native IOAudio2 HAL, native Metal frontend/bridge and complete
protocol4 Metal bundle have built successfully after upstream integration.
The selected existing Rust archive and signed Turnip input are retained; original
Apple programs are not re-signed or modified. These are host compilation results,
not device qualification. The complete matching kernel/boot/installation/startup
remain outstanding at this source checkpoint. IMS remains paused.

The full DEVELOPMENT arm64e/chained/size kernel and matching boot package have
now built successfully. Actual case-sensitive APFS volume UUIDs match the
compiled source header and package. Fresh import/closure derivation has zero
unresolved imports across31 retained native components. REC target geometry
passed and the authorized three-window installation has started. This update
does not claim completion of Data writing or device startup.
