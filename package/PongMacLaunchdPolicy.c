/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Non-destructive launchd disabled.plist policy for Pong macOS 27.3, matching
 * UniXNU-sheng BootWatchdogPolicy.c: disable heavy diagnostic/telemetry daemons
 * that consume CPU or crash-loop (ReportMemoryException, PerfPowerServices, coreduetd).
 */
#include <kern/kalloc.h>
#include <mach/mach_time.h>
#include <pexpert/pexpert.h>
#include <sys/fcntl.h>
#include <sys/mount_internal.h>
#include <sys/systm.h>
#include <sys/sysproto.h>
#include <sys/uio.h>
#include <sys/vnode.h>

#define DATA_PATH "/System/Volumes/Data"
#define LAUNCHD_DB_DIR DATA_PATH "/private/var/db/com.apple.xpc.launchd"
#define LAUNCHD_DISABLED LAUNCHD_DB_DIR "/disabled.plist"
#define LAUNCHD_MIGRATED LAUNCHD_DB_DIR "/disabled.migrated"
#define DISPLAY_OVR_DIR0 DATA_PATH "/Library/Displays"
#define DISPLAY_OVR_DIR1 DISPLAY_OVR_DIR0 "/Contents"
#define DISPLAY_OVR_DIR2 DISPLAY_OVR_DIR1 "/Resources"
#define DISPLAY_OVR_DIR3 DISPLAY_OVR_DIR2 "/Overrides"
#define DISPLAY_OVR_DIR4 DISPLAY_OVR_DIR3 "/DisplayVendorID-55d8"
#define DISPLAY_OVR_PATH DISPLAY_OVR_DIR4 "/DisplayProductID-1"
#define LIB_PREFS_DIR DATA_PATH "/Library/Preferences"
#define WS_PLIST_PATH LIB_PREFS_DIR "/com.apple.windowserver.plist"
#define WS_DISPLAYS_PLIST_PATH LIB_PREFS_DIR "/com.apple.windowserver.displays.plist"
#define WS_DISPLAYS_RESET_MARK LIB_PREFS_DIR "/.pong-ws-displays-hidpi-v3"
#define WS_DISPLAYS_CLEAN_MARK LIB_PREFS_DIR "/.pong-ws-displays-bplist-rot270-hidpi-v7"
#define LAUNCH_AGENTS_DIR DATA_PATH "/Library/LaunchAgents"
#define ROTATE_AGENT_PATH LAUNCH_AGENTS_DIR "/org.unixnu.pong-rotate.plist"
#define ROTATE_PREF_PATH LIB_PREFS_DIR "/.pong-rotation-deg"
#define LAUNCHD_RESTORE_MARK LIB_PREFS_DIR "/.pong-launchd-restore-v7"
#define FF_DIR0 LIB_PREFS_DIR "/FeatureFlags"

#define FF_DIR1 FF_DIR0 "/Domain"
#define BT_FF_PATH FF_DIR1 "/BluetoothFeatures.plist"

static int
write_atomic(proc_t process, vfs_context_t vfs, mount_t mount, user_addr_t scratch,
             const char *dst_path, const char *data, size_t len)
{
	char tmp[192];
	int tlen = snprintf(tmp, sizeof(tmp), "%s.pong-%llx", dst_path, (unsigned long long)mach_absolute_time());
	if (tlen < 0 || (size_t)tlen >= sizeof(tmp)) {
		return ENAMETOOLONG;
	}
	vnode_t node = NULLVP;
	int err = vnode_open(tmp, FWRITE | O_CREAT | O_EXCL | O_NOFOLLOW, 0644, 0, &node, vfs);
	if (err) {
		return err;
	}
	if (!vnode_isreg(node) || vnode_mount(node) != mount) {
		err = EINVAL;
	}
	if (!err && len) {
		int rem = 0;
		err = vn_rdwr(UIO_WRITE, node, (caddr_t)(uintptr_t)data, (int)len, 0,
		    UIO_SYSSPACE, IO_NOAUTH | IO_UNIT, vfs_context_ucred(vfs), &rem, process);
		if (!err && rem) {
			err = EIO;
		}
	}
	if (!err) {
		struct vnode_attr attr;
		VATTR_INIT(&attr);
		VATTR_SET(&attr, va_uid, 0);
		VATTR_SET(&attr, va_gid, 0);
		VATTR_SET(&attr, va_mode, 0644);
		err = vnode_setattr(node, &attr, vfs);
	}
	if (!err) {
		err = VNOP_FSYNC(node, MNT_WAIT, vfs);
	}
	int cerr = vnode_close(node, FWRITE, vfs);
	if (!err) {
		err = cerr;
	}
	int32_t ign = 0;
	int cperr = copyout(tmp, scratch, (size_t)tlen + 1);
	if (!err) {
		err = cperr;
	}
	if (!err) {
		err = copyout(dst_path, scratch + sizeof(tmp), strlen(dst_path) + 1);
	}
	if (!err) {
		struct rename_args ra = { .from = scratch, .to = scratch + sizeof(tmp) };
		err = rename(process, &ra, &ign);
	}
	if (err && !cperr) {
		struct unlink_args ua = { .path = scratch };
		(void)unlink(process, &ua, &ign);
	}
	return err;
}

static void
ensure_display_override(proc_t process, vfs_context_t vfs, mount_t mount, user_addr_t scratch)
{
	static const char plist[] =
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
		"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		"<plist version=\"1.0\"><dict>\n"
		"\t<key>DisplayVendorID</key>\n"
		"\t<integer>21976</integer>\n"
		"\t<key>DisplayProductID</key>\n"
		"\t<integer>1</integer>\n"
		"\t<key>DisplayProductName</key>\n"
		"\t<string>Pong Display</string>\n"
		"\t<key>target-default-ppmm</key>\n"
		"\t<real>7.8</real>\n"
		"\t<key>default-resolution</key>\n"
		"\t<data>AAAEOAAACWwAAAABACAAAA==</data>\n"
		"\t<key>scale-resolutions</key>\n"
		"\t<array>\n"
		"\t\t<data>AAAEOAAACWwAAAABACAAAA==</data>\n"
		"\t\t<data>AAAEOAAACWwAAAAJACAAAA==</data>\n"
		"\t\t<data>AAACHAAABLYAAAABAAAAAA==</data>\n"
		"\t\t<data>AAAFAAAACyoAAAABACAAAA==</data>\n"
		"\t\t<data>AAAFAAAACyoAAAAJACAAAA==</data>\n"
		"\t\t<data>AAACgAAABZUAAAABAAAAAA==</data>\n"
		"\t\t<data>AAAFoAAADJAAAAABACAAAA==</data>\n"
		"\t\t<data>AAAFoAAADJAAAAAJACAAAA==</data>\n"
		"\t\t<data>AAAC0AAABkgAAAABAAAAAA==</data>\n"
		"\t\t<data>AAAGQAAADfYAAAABACAAAA==</data>\n"
		"\t\t<data>AAAGQAAADfYAAAAJACAAAA==</data>\n"
		"\t\t<data>AAADIAAABvsAAAABAAAAAA==</data>\n"
		"\t\t<data>AAAEOAAACWwAAAABAAAAAA==</data>\n"
		"\t</array>\n"
		"</dict></plist>\n";
	const size_t want_len = sizeof(plist) - 1;
	vnode_t node = NULLVP;
	if (vnode_open(DISPLAY_OVR_PATH, FREAD | O_NOFOLLOW, 0, 0, &node, vfs) == 0) {
		struct vnode_attr attr;
		VATTR_INIT(&attr);
		VATTR_WANTED(&attr, va_data_size);
		bool matches = false;
		if (vnode_getattr(node, &attr, vfs) == 0 && vnode_isreg(node) && vnode_mount(node) == mount &&
		    VATTR_IS_SUPPORTED(&attr, va_data_size) && attr.va_data_size == want_len) {
			char existing[2048];
			if (want_len <= sizeof(existing)) {
				int rem = 0;
				if (vn_rdwr(UIO_READ, node, existing, (int)want_len, 0, UIO_SYSSPACE,
				            IO_NOAUTH, vfs_context_ucred(vfs), &rem, process) == 0 && !rem) {
					matches = (memcmp(existing, plist, want_len) == 0);
				}
			}
		}
		(void)vnode_close(node, FREAD, vfs);
		if (matches) return;
	}
	static const char *const dirs[] = {
		DISPLAY_OVR_DIR0, DISPLAY_OVR_DIR1, DISPLAY_OVR_DIR2, DISPLAY_OVR_DIR3, DISPLAY_OVR_DIR4,
	};
	for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); ++i) {
		if (copyout(dirs[i], scratch, strlen(dirs[i]) + 1) == 0) {
			struct mkdir_args md = { .path = scratch, .mode = 0755 };
			int32_t ign = 0;
			(void)mkdir(process, &md, &ign);
		}
	}
	int werr = write_atomic(process, vfs, mount, scratch, DISPLAY_OVR_PATH, plist, want_len);
	if (werr == 0) {
		(void)VFS_SYNC(mount, MNT_WAIT, vfs);
		printf("Pong display policy: installed HiDPI override DisplayVendorID-55d8/DisplayProductID-1 default=540x1206@2x (%zu bytes)\n", want_len);
	} else {
		printf("Pong display policy: HiDPI override write failed err=%d\n", werr);
	}
}

static void
ensure_dir(proc_t process, user_addr_t scratch, const char *path)
{
	if (copyout(path, scratch, strlen(path) + 1) == 0) {
		struct mkdir_args md = { .path = scratch, .mode = 0755 };
		int32_t ign = 0;
		(void)mkdir(process, &md, &ign);
	}
}

static void
ensure_windowserver_hidpi(proc_t process, vfs_context_t vfs, mount_t mount, user_addr_t scratch, char *buf, char *out, size_t cap)
{
	static const char key_line[] = "\t<key>DisplayResolutionEnabled</key>\n\t<true/>\n";
	static const char fresh_plist[] =
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
		"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		"<plist version=\"1.0\"><dict>\n"
		"\t<key>DisplayResolutionEnabled</key>\n"
		"\t<true/>\n"
		"</dict></plist>\n";
	ensure_dir(process, scratch, LIB_PREFS_DIR);
	vnode_t mnode = NULLVP;
	const bool reset_done = (vnode_open(WS_DISPLAYS_RESET_MARK, FREAD | O_NOFOLLOW, 0, 0, &mnode, vfs) == 0);
	if (reset_done) (void)vnode_close(mnode, FREAD, vfs);
	vnode_t rnode = NULLVP;
	const bool clean_done = (vnode_open(WS_DISPLAYS_CLEAN_MARK, FREAD | O_NOFOLLOW, 0, 0, &rnode, vfs) == 0);
	if (clean_done) (void)vnode_close(rnode, FREAD, vfs);
	if (!clean_done) {
		static const unsigned char rot270_bplist[] = {
		0x62, 0x70, 0x6c, 0x69, 0x73, 0x74, 0x30, 0x30, 0xd1, 0x01, 0x02, 0x5f, 0x10, 0x12, 0x44, 0x69,
		0x73, 0x70, 0x6c, 0x61, 0x79, 0x41, 0x6e, 0x79, 0x55, 0x73, 0x65, 0x72, 0x53, 0x65, 0x74, 0x73,
		0xd3, 0x03, 0x04, 0x05, 0x06, 0x27, 0x28, 0x57, 0x43, 0x6f, 0x6e, 0x66, 0x69, 0x67, 0x73, 0x59,
		0x55, 0x6e, 0x64, 0x65, 0x72, 0x73, 0x63, 0x61, 0x6e, 0x57, 0x56, 0x65, 0x72, 0x73, 0x69, 0x6f,
		0x6e, 0xa1, 0x07, 0xd3, 0x08, 0x09, 0x0a, 0x0b, 0x0b, 0x0c, 0x5d, 0x43, 0x6f, 0x6e, 0x66, 0x69,
		0x67, 0x56, 0x65, 0x72, 0x73, 0x69, 0x6f, 0x6e, 0x5f, 0x10, 0x14, 0x44, 0x65, 0x66, 0x61, 0x75,
		0x6c, 0x74, 0x43, 0x6f, 0x6e, 0x66, 0x69, 0x67, 0x56, 0x65, 0x72, 0x73, 0x69, 0x6f, 0x6e, 0x5d,
		0x44, 0x69, 0x73, 0x70, 0x6c, 0x61, 0x79, 0x43, 0x6f, 0x6e, 0x66, 0x69, 0x67, 0x10, 0x01, 0xa1,
		0x0d, 0xd4, 0x0e, 0x0f, 0x10, 0x11, 0x12, 0x24, 0x25, 0x26, 0x5b, 0x43, 0x75, 0x72, 0x72, 0x65,
		0x6e, 0x74, 0x49, 0x6e, 0x66, 0x6f, 0x58, 0x52, 0x6f, 0x74, 0x61, 0x74, 0x69, 0x6f, 0x6e, 0x54,
		0x55, 0x55, 0x49, 0x44, 0x5c, 0x55, 0x6e, 0x6d, 0x69, 0x72, 0x72, 0x6f, 0x72, 0x49, 0x6e, 0x66,
		0x6f, 0xda, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f, 0x20,
		0x20, 0x20, 0x21, 0x21, 0x22, 0x23, 0x55, 0x44, 0x65, 0x70, 0x74, 0x68, 0x54, 0x48, 0x69, 0x67,
		0x68, 0x52, 0x48, 0x7a, 0x59, 0x49, 0x73, 0x47, 0x65, 0x6e, 0x6c, 0x6f, 0x63, 0x6b, 0x56, 0x49,
		0x73, 0x4c, 0x69, 0x6e, 0x6b, 0x55, 0x49, 0x73, 0x56, 0x52, 0x52, 0x57, 0x4f, 0x72, 0x69, 0x67,
		0x69, 0x6e, 0x58, 0x57, 0x4f, 0x72, 0x69, 0x67, 0x69, 0x6e, 0x59, 0x55, 0x53, 0x63, 0x61, 0x6c,
		0x65, 0x54, 0x57, 0x69, 0x64, 0x65, 0x10, 0x04, 0x23, 0x40, 0x92, 0xd8, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x23, 0x40, 0x5e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x23, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00, 0x23, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x23, 0x40, 0x80,
		0xe0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x23, 0x40, 0x70, 0xe0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5f,
		0x10, 0x24, 0x30, 0x45, 0x45, 0x38, 0x30, 0x37, 0x45, 0x39, 0x2d, 0x32, 0x41, 0x37, 0x46, 0x2d,
		0x35, 0x46, 0x38, 0x33, 0x2d, 0x38, 0x33, 0x45, 0x44, 0x2d, 0x30, 0x34, 0x31, 0x42, 0x41, 0x30,
		0x39, 0x38, 0x34, 0x41, 0x36, 0x46, 0xda, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b,
		0x1c, 0x1d, 0x1e, 0x1f, 0x20, 0x20, 0x20, 0x21, 0x21, 0x22, 0x23, 0xd1, 0x25, 0x21, 0x10, 0x02,
		0x00, 0x08, 0x00, 0x0b, 0x00, 0x20, 0x00, 0x27, 0x00, 0x2f, 0x00, 0x39, 0x00, 0x41, 0x00, 0x43,
		0x00, 0x4a, 0x00, 0x58, 0x00, 0x6f, 0x00, 0x7d, 0x00, 0x7f, 0x00, 0x81, 0x00, 0x8a, 0x00, 0x96,
		0x00, 0x9f, 0x00, 0xa4, 0x00, 0xb1, 0x00, 0xc6, 0x00, 0xcc, 0x00, 0xd1, 0x00, 0xd4, 0x00, 0xde,
		0x00, 0xe5, 0x00, 0xeb, 0x00, 0xf3, 0x00, 0xfb, 0x01, 0x01, 0x01, 0x06, 0x01, 0x08, 0x01, 0x11,
		0x01, 0x1a, 0x01, 0x1b, 0x01, 0x24, 0x01, 0x2d, 0x01, 0x36, 0x01, 0x3f, 0x01, 0x66, 0x01, 0x7b,
		0x01, 0x7e, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x00, 0x29, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		0x01, 0x80,
		};
		int werr = write_atomic(process, vfs, mount, scratch, WS_DISPLAYS_PLIST_PATH,
		    (const char *)rot270_bplist, sizeof(rot270_bplist));
		if (werr == 0) {
			(void)write_atomic(process, vfs, mount, scratch, WS_DISPLAYS_CLEAN_MARK, "1\n", 2);
			(void)VFS_SYNC(mount, MNT_WAIT, vfs);
			printf("Pong display policy: seeded native bplist00 windowserver.displays.plist Rotation=270.0 Scale=2.0 Underscan=0.0 (%zu B)\n", sizeof(rot270_bplist));
		} else {
			printf("Pong display policy: bplist00 displays.plist write failed err=%d\n", werr);
		}
	}
	/* Remove deprecated userland pong-rotate LaunchAgent and pref file if present. */
	{
		static const char *const drop_paths[] = { ROTATE_AGENT_PATH, ROTATE_PREF_PATH };
		bool removed_any = false;
		for (size_t i = 0; i < sizeof(drop_paths) / sizeof(drop_paths[0]); ++i) {
			vnode_t dnode = NULLVP;
			if (vnode_open(drop_paths[i], FREAD | O_NOFOLLOW, 0, 0, &dnode, vfs) == 0) {
				(void)vnode_close(dnode, FREAD, vfs);
				if (copyout(drop_paths[i], scratch, strlen(drop_paths[i]) + 1) == 0) {
					struct unlink_args ua = { .path = scratch };
					int32_t ign = 0;
					if (unlink(process, &ua, &ign) == 0) {
						removed_any = true;
						printf("Pong display policy: removed deprecated %s\n", drop_paths[i]);
					}
				}
			}
		}
		if (removed_any) {
			(void)VFS_SYNC(mount, MNT_WAIT, vfs);
		}
	}
	vnode_t node = NULLVP;
	int err = vnode_open(WS_PLIST_PATH, FREAD | O_NOFOLLOW, 0, 0, &node, vfs);
	if (err == ENOENT) {
		int werr = write_atomic(process, vfs, mount, scratch, WS_PLIST_PATH, fresh_plist, sizeof(fresh_plist) - 1);
		if (werr == 0) {
			(void)VFS_SYNC(mount, MNT_WAIT, vfs);
			printf("Pong display policy: created windowserver.plist DisplayResolutionEnabled=true\n");
		} else {
			printf("Pong display policy: windowserver.plist write failed err=%d\n", werr);
		}
		return;
	}
	if (err != 0) return;
	struct vnode_attr attr;
	VATTR_INIT(&attr); VATTR_WANTED(&attr, va_data_size);
	size_t in_len = 0;
	if (vnode_getattr(node, &attr, vfs) == 0 && vnode_isreg(node) && vnode_mount(node) == mount &&
	    VATTR_IS_SUPPORTED(&attr, va_data_size) && attr.va_data_size < cap) {
		in_len = (size_t)attr.va_data_size;
		int rem = 0;
		if (in_len && (vn_rdwr(UIO_READ, node, buf, (int)in_len, 0, UIO_SYSSPACE,
		                       IO_NOAUTH, vfs_context_ucred(vfs), &rem, process) != 0 || rem)) {
			(void)vnode_close(node, FREAD, vfs);
			return;
		}
		buf[in_len] = 0;
	} else {
		(void)vnode_close(node, FREAD, vfs);
		return;
	}
	(void)vnode_close(node, FREAD, vfs);
	if (in_len >= 6 && memcmp(buf, "bplist", 6) == 0) {
		printf("Pong display policy: windowserver.plist is binary (%zu bytes), left intact\n", in_len);
		return;
	}
	if (in_len && strnstr(buf, "DisplayResolutionEnabled", in_len)) { printf("Pong display policy: windowserver.plist DisplayResolutionEnabled present (%zu bytes)\n", in_len); return; }
	const char *ins = in_len ? strnstr(buf, "</dict>", in_len) : NULL;
	if (!ins) return;
	size_t pre = (size_t)(ins - buf);
	if (pre + sizeof(key_line) + (in_len - pre) >= cap) return;
	memcpy(out, buf, pre);
	out[pre] = 0;
	strlcat(out, key_line, cap);
	strlcat(out, ins, cap);
	if (write_atomic(process, vfs, mount, scratch, WS_PLIST_PATH, out, strlen(out)) == 0) {
		(void)VFS_SYNC(mount, MNT_WAIT, vfs);
		printf("Pong display policy: enabled DisplayResolutionEnabled in windowserver.plist\n");
	}
}

static void
remove_stale_bt_feature_flags(proc_t process, vfs_context_t vfs, mount_t mount, user_addr_t scratch)
{
	if (copyout(BT_FF_PATH, scratch, sizeof(BT_FF_PATH)) == 0) {
		struct unlink_args ua = { .path = scratch };
		int32_t ign = 0;
		int err = unlink(process, &ua, &ign);
		if (err == 0) {
			(void)VFS_SYNC(mount, MNT_WAIT, vfs);
			printf("Pong audio policy: removed stale BluetoothFeatures.plist\n");
		} else if (err != ENOENT) {
			printf("Pong audio policy: BluetoothFeatures.plist unlink err=%d\n", err);
		}
	}
}

void
pong_macos_launchd_policy(proc_t process, user_addr_t scratch, vnode_t root)
{
	unsigned persistent = 0;
	if (!PE_parse_boot_argn("pong_data_require_persist", &persistent, sizeof(persistent)) || persistent != 1) {
		return;
	}
	static const char *const jobs[] = {
		"com.apple.ReportMemoryException",
		"com.apple.PerfPowerServices",
		"com.apple.PerfPowerServicesExtended",
		"com.apple.perfpowermetricd",
		"com.apple.coreduetd",
		"com.apple.photoanalysisd",
		"com.apple.mediaanalysisd",
		"com.apple.mediastream.mstreamd",
		"com.apple.biomesyncd",
		"com.apple.metrickitd",
		"com.apple.SubmitDiagInfo",
		"com.apple.diagnostics_agent",
		"com.apple.siriinferenced",
		"com.apple.siriknowledged",
		"com.apple.siriactionsd",
		"com.apple.duetexpertd",
		"com.apple.modelcatalogd",
		"com.apple.analyticsd",
		"com.apple.spindump",
		"com.apple.routined",
		"com.apple.audioaccessoryd",
		"com.apple.BTServer.cloudpairing",
		"com.apple.metadata.mds",
		"com.apple.metadata.mds.index",
		"com.apple.metadata.mds.scan",
		"com.apple.corespotlightd",
		"com.apple.mdsync",
		"com.apple.bird",
		"com.apple.cloudd",
		"com.apple.itunescloudd",
		"com.apple.suggestd",
		"com.apple.triald",
		"com.apple.contextstored",
		"com.apple.knowledge-agent",
		"com.apple.chronod",
		"com.apple.parsecd",
		"com.apple.tipsd",
		"com.apple.promotedcontentd",
		"com.apple.eligibilityd",
		"com.apple.UsageTrackingAgent",
		"com.apple.softwareupdated",
		"com.apple.calaccessd",
		"com.apple.remindd",
		"com.apple.ScreenTimeAgent",
		"com.apple.amsengagementd",
		"com.apple.rapportd",
		"com.apple.sharingd",
	};
	static const char xml_head[] =
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
		"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		"<plist version=\"1.0\"><dict>\n";
	static const char xml_tail[] = "</dict></plist>\n";

	const size_t cap = 8192;
	char *buf = kalloc_data(cap, Z_WAITOK);
	char *out = kalloc_data(cap, Z_WAITOK);
	if (!buf || !out) {
		goto cleanup;
	}
	vfs_context_t vfs = vfs_context_current();
	mount_t mount = vnode_mount(root);
	user_addr_t dir_scratch = scratch + 0xb00;
	size_t in_len = 0;
	bool existed = false;

	vnode_t node = NULLVP;
	int err = vnode_open(LAUNCHD_DISABLED, FREAD | O_NOFOLLOW, 0, 0, &node, vfs);
	if (!err) {
		existed = true;
		struct vnode_attr attr;
		VATTR_INIT(&attr);
		VATTR_WANTED(&attr, va_data_size);
		err = vnode_getattr(node, &attr, vfs);
		if (!err && vnode_isreg(node) && vnode_mount(node) == mount &&
		    VATTR_IS_SUPPORTED(&attr, va_data_size) && attr.va_data_size < cap) {
			in_len = (size_t)attr.va_data_size;
			if (in_len) {
				int rem = 0;
				err = vn_rdwr(UIO_READ, node, buf, (int)in_len, 0, UIO_SYSSPACE,
				    IO_NOAUTH, vfs_context_ucred(vfs), &rem, process);
				if (!err && rem) {
					err = EIO;
				}
			}
			buf[in_len] = 0;
		} else {
			err = EOVERFLOW;
		}
		(void)vnode_close(node, FREAD, vfs);
		if (err || (in_len && strncmp(buf, "<?xml ", 6) != 0)) {
			goto cleanup;
		}
	} else if (err != ENOENT) {
		goto cleanup;
	}

	const char *insert_at = existed && in_len ? strnstr(buf, "</dict>", in_len) : NULL;
	if (existed && in_len && !insert_at) {
		goto cleanup;
	}
	/* Bench mode: keep pure-background indexing/iCloud/telemetry daemons disabled. */
	bool pruned_any = false;
	const bool restore_done = true;
	if (!restore_done && existed && in_len) {
		static const char *const keep_enabled[] = {
			"com.apple.metadata.mds",
			"com.apple.metadata.mds.index",
			"com.apple.metadata.mds.scan",
			"com.apple.corespotlightd",
			"com.apple.mdsync",
			"com.apple.bird",
			"com.apple.cloudd",
			"com.apple.itunescloudd",
			"com.apple.suggestd",
			"com.apple.triald",
			"com.apple.contextstored",
			"com.apple.knowledge-agent",
			"com.apple.chronod",
			"com.apple.parsecd",
			"com.apple.tipsd",
			"com.apple.promotedcontentd",
			"com.apple.eligibilityd",
			"com.apple.UsageTrackingAgent",
			"com.apple.homed",
			"com.apple.searchpartyd",
			"com.apple.softwareupdated",
			"com.apple.calaccessd",
			"com.apple.remindd",
			"com.apple.ScreenTimeAgent",
			"com.apple.amsengagementd",
			"com.apple.rapportd",
			"com.apple.sharingd",
		};
		size_t dst_len = 0;
		size_t pos = 0;
		while (pos < in_len && dst_len < cap - 1) {
			size_t line_end = pos;
			while (line_end < in_len && buf[line_end] != '\n') ++line_end;
			size_t next_pos = (line_end < in_len) ? (line_end + 1) : in_len;
			bool drop = false;
			for (size_t k = 0; k < sizeof(keep_enabled) / sizeof(keep_enabled[0]); ++k) {
				char needle[96];
				int nl = snprintf(needle, sizeof(needle), "<key>%s</key>", keep_enabled[k]);
				if (nl > 0 && strnstr(buf + pos, needle, next_pos - pos) != NULL) {
					drop = true;
					break;
				}
			}
			if (drop) {
				pruned_any = true;
				/* If <true/>/<false/> is on the following line, skip it too. */
				if (strnstr(buf + pos, "<true/>", next_pos - pos) == NULL &&
				    strnstr(buf + pos, "<false/>", next_pos - pos) == NULL && next_pos < in_len) {
					size_t le2 = next_pos;
					while (le2 < in_len && buf[le2] != '\n') ++le2;
					size_t np2 = (le2 < in_len) ? (le2 + 1) : in_len;
					if (strnstr(buf + next_pos, "<true/>", np2 - next_pos) != NULL ||
					    strnstr(buf + next_pos, "<false/>", np2 - next_pos) != NULL) {
						next_pos = np2;
					}
				}
			} else {
				size_t cl = next_pos - pos;
				if (dst_len + cl >= cap) break;
				memcpy(out + dst_len, buf + pos, cl);
				dst_len += cl;
			}
			pos = next_pos;
		}
		if (pruned_any && dst_len < cap) {
			out[dst_len] = 0;
			memcpy(buf, out, dst_len + 1);
			in_len = dst_len;
			insert_at = strnstr(buf, "</dict>", in_len);
			printf("Pong launchd policy: restored user-facing daemons (pruned -> %zu B)\n", in_len);
		}
		ensure_dir(process, dir_scratch, LIB_PREFS_DIR);
		(void)write_atomic(process, vfs, mount, dir_scratch, LAUNCHD_RESTORE_MARK, "1\n", 2);
		(void)VFS_SYNC(mount, MNT_WAIT, vfs);
	} else if (!restore_done) {
		ensure_dir(process, dir_scratch, LIB_PREFS_DIR);
		(void)write_atomic(process, vfs, mount, dir_scratch, LAUNCHD_RESTORE_MARK, "1\n", 2);
		(void)VFS_SYNC(mount, MNT_WAIT, vfs);
	}
	bool need_any = pruned_any;
	for (size_t i = 0; i < sizeof(jobs) / sizeof(jobs[0]); ++i) {
		char key[96];
		int kn = snprintf(key, sizeof(key), "<key>%s</key>", jobs[i]);
		if (kn > 0 && (size_t)kn < sizeof(key) && (!existed || !in_len || !strnstr(buf, key, in_len))) {
			need_any = true;
			break;
		}
	}
	if (!need_any) {
		goto post_disabled;
	}

	out[0] = 0;
	if (existed && in_len) {
		size_t prefix = (size_t)(insert_at - buf);
		if (prefix >= cap) {
			goto cleanup;
		}
		memcpy(out, buf, prefix);
		out[prefix] = 0;
	} else {
		strlcat(out, xml_head, cap);
	}
	for (size_t i = 0; i < sizeof(jobs) / sizeof(jobs[0]); ++i) {
		char key[96];
		char entry[128];
		snprintf(key, sizeof(key), "<key>%s</key>", jobs[i]);
		if (existed && in_len && strnstr(buf, key, in_len)) {
			continue;
		}
		snprintf(entry, sizeof(entry), "\t<key>%s</key>\n\t<true/>\n", jobs[i]);
		if (strlcat(out, entry, cap) >= cap) {
			goto cleanup;
		}
	}
	if (strlcat(out, (existed && in_len) ? insert_at : xml_tail, cap) >= cap) {
		goto cleanup;
	}

	if (copyout(LAUNCHD_DB_DIR, dir_scratch, strlen(LAUNCHD_DB_DIR) + 1) == 0) {
		struct mkdir_args md = { .path = dir_scratch, .mode = 0755 };
		int32_t ign = 0;
		(void)mkdir(process, &md, &ign);
	}
	const size_t out_len = strlen(out);
	if (write_atomic(process, vfs, mount, dir_scratch, LAUNCHD_DISABLED, out, out_len) == 0) {
		vnode_t mnode = NULLVP;
		if (vnode_open(LAUNCHD_MIGRATED, FWRITE | O_CREAT | O_NOFOLLOW, 0644, 0, &mnode, vfs) == 0) {
			(void)vnode_close(mnode, FWRITE, vfs);
		}
		(void)VFS_SYNC(mount, MNT_WAIT, vfs);
		printf("Pong launchd policy: bench mode disabled %zu background daemons (%zu bytes)\n", sizeof(jobs) / sizeof(jobs[0]), out_len);
	}
post_disabled:
	ensure_display_override(process, vfs, mount, dir_scratch);
	ensure_windowserver_hidpi(process, vfs, mount, dir_scratch, buf, out, cap);
	remove_stale_bt_feature_flags(process, vfs, mount, dir_scratch);
cleanup:
	if (buf) kfree_data(buf, cap);
	if (out) kfree_data(out, cap);
}
