#include <kern/kalloc.h>
#include <pexpert/pexpert.h>
#include <sys/dirent.h>
#include <sys/fcntl.h>
#include <sys/mount_internal.h>
#include <sys/systm.h>
#include <sys/sysproto.h>
#include <sys/uio.h>
#include <sys/vnode.h>

#include "PongMacSetupFixture.h"

#define DATA_PATH "/System/Volumes/Data"
#define LOCAL_DB DATA_PATH "/private/var/db/dslocal/nodes/Default"
#define TEST_HOME DATA_PATH "/Users/pongadmin"
#define SETUP_DONE DATA_PATH "/private/var/db/.AppleSetupDone"
#define TEST_UID 501
#define STAFF_GID 20

struct setup_context {
	proc_t process;
	vfs_context_t vfs;
	mount_t mount;
	user_addr_t scratch;
};

struct setup_file {
	const char *path;
	const unsigned char *before;
	size_t before_size;
	const unsigned char *after;
	size_t after_size;
	uid_t owner;
	gid_t group;
	mode_t mode;
};

static const struct setup_file setup_files[] = {
	{ LOCAL_DB "/groups/admin.plist", admin_before, sizeof(admin_before),
	    admin_after, sizeof(admin_after), 0, 0, 0600 },
	{ LOCAL_DB "/groups/staff.plist", staff_before, sizeof(staff_before),
	    staff_after, sizeof(staff_after), 0, 0, 0600 },
	{ LOCAL_DB "/users/pongadmin.plist", NULL, 0,
	    user_record, sizeof(user_record), 0, 0, 0600 },
	{ TEST_HOME "/.skipbuddy", NULL, 0, NULL, 0, TEST_UID, STAFF_GID, 0600 },
	{ TEST_HOME "/Library/Preferences/com.apple.dock.plist", NULL, 0,
	    dock_preferences, sizeof(dock_preferences), TEST_UID, STAFF_GID, 0600 },
	{ SETUP_DONE, NULL, 0, NULL, 0, 0, 0, 0644 },
};

static bool
known_user(const char *name)
{
	if (!strcmp(name, ".") || !strcmp(name, "..") || !strcmp(name, "pongadmin.plist")) {
		return true;
	}
	for (size_t index = 0; index < sizeof(stock_users) / sizeof(stock_users[0]); ++index) {
		if (!strcmp(name, stock_users[index])) {
			return true;
		}
	}
	return false;
}

static int
check_local_users(const struct setup_context *context)
{
	vnode_t users;
	int error = vnode_lookup(LOCAL_DB "/users", VNODE_LOOKUP_NOFOLLOW, &users, context->vfs);
	if (error) {
		return error;
	}
	if (!vnode_isdir(users) || vnode_mount(users) != context->mount) {
		vnode_put(users);
		return EINVAL;
	}

	const size_t capacity = 4096;
	char *buffer = kalloc_data(capacity, Z_WAITOK);
	uio_t uio = uio_create(1, 0, UIO_SYSSPACE, UIO_READ);
	int eof = 0;
	off_t offset = 0;
	if (!buffer || !uio) {
		error = ENOMEM;
	}
	for (unsigned batch = 0; !error && !eof; ++batch) {
		if (batch == 16) {
			error = EOVERFLOW;
			break;
		}
		int entries = 0;
		uio_reset(uio, offset, UIO_SYSSPACE, UIO_READ);
		error = uio_addiov(uio, CAST_USER_ADDR_T(buffer), capacity);
		if (!error) {
			error = VNOP_READDIR(users, uio, 0, &eof, &entries, context->vfs);
		}
		const size_t bytes = capacity - (size_t)uio_resid(uio);
		for (size_t position = 0; !error && position < bytes;) {
			const size_t header = offsetof(struct dirent, d_name);
			const struct dirent *entry = (const struct dirent *)(buffer + position);
			if (bytes - position < header || entry->d_reclen > bytes - position ||
			    entry->d_reclen <= header + entry->d_namlen || entry->d_name[entry->d_namlen]) {
				error = EIO;
				break;
			}
			if (entry->d_ino && !known_user(entry->d_name)) {
				error = EEXIST;
				break;
			}
			position += entry->d_reclen;
		}
		if (!eof && offset == uio_offset(uio)) {
			error = error ? error : EIO;
		}
		offset = uio_offset(uio);
	}
	if (uio) {
		uio_free(uio);
	}
	if (buffer) {
		kfree_data(buffer, capacity);
	}
	vnode_put(users);
	return error;
}

static int
file_status(const struct setup_context *context, const struct setup_file *file, bool *write_needed)
{
	vnode_t node;
	int error = vnode_open(file->path, FREAD | O_NOFOLLOW, 0, 0, &node, context->vfs);
	if (error == ENOENT && !file->before) {
		*write_needed = true;
		return 0;
	}
	if (error) {
		return error;
	}

	unsigned char buffer[1024];
	struct vnode_attr attr;
	VATTR_INIT(&attr);
	VATTR_WANTED(&attr, va_data_size);
	VATTR_WANTED(&attr, va_uid);
	error = vnode_getattr(node, &attr, context->vfs);
	if (!error && (!vnode_isreg(node) || vnode_mount(node) != context->mount ||
	    !VATTR_IS_SUPPORTED(&attr, va_data_size) || !VATTR_IS_SUPPORTED(&attr, va_uid) ||
	    attr.va_uid != file->owner || attr.va_data_size > sizeof(buffer))) {
		error = EINVAL;
	}
	if (!error && attr.va_data_size) {
		int remaining;
		error = vn_rdwr(UIO_READ, node, (caddr_t)buffer, (int)attr.va_data_size, 0,
		    UIO_SYSSPACE, IO_NOAUTH, vfs_context_ucred(context->vfs), &remaining, context->process);
		if (!error && remaining) {
			error = EIO;
		}
	}
	if (!error) {
		if (attr.va_data_size == file->after_size &&
		    (!file->after_size || !memcmp(buffer, file->after, file->after_size))) {
			*write_needed = false;
		} else if (file->before && attr.va_data_size == file->before_size &&
		    !memcmp(buffer, file->before, file->before_size)) {
			*write_needed = true;
		} else {
			error = EEXIST;
		}
	}
	int close_error = vnode_close(node, FREAD, context->vfs);
	return error ? error : close_error;
}

static int
setup_directory(const struct setup_context *context, const char *path, mode_t mode)
{
	struct mkdir_args args = { .path = context->scratch, .mode = mode };
	int32_t ignored;
	int error = copyout(path, args.path, strlen(path) + 1);
	if (error) {
		return error;
	}
	const int created = mkdir(context->process, &args, &ignored);
	if (created && created != EEXIST) {
		return created;
	}
	vnode_t node;
	error = vnode_lookup(path, VNODE_LOOKUP_NOFOLLOW, &node, context->vfs);
	if (error) {
		return error;
	}
	struct vnode_attr attr;
	VATTR_INIT(&attr);
	if (!vnode_isdir(node) || vnode_mount(node) != context->mount) {
		error = EINVAL;
	} else if (!created) {
		VATTR_SET(&attr, va_uid, TEST_UID);
		VATTR_SET(&attr, va_gid, STAFF_GID);
		VATTR_SET(&attr, va_mode, mode);
		error = vnode_setattr(node, &attr, context->vfs);
	} else {
		VATTR_WANTED(&attr, va_uid);
		VATTR_WANTED(&attr, va_gid);
		error = vnode_getattr(node, &attr, context->vfs);
		if (!error && (!VATTR_IS_SUPPORTED(&attr, va_uid) || !VATTR_IS_SUPPORTED(&attr, va_gid) ||
		    attr.va_uid != TEST_UID || attr.va_gid != STAFF_GID)) {
			error = EEXIST;
		}
	}
	vnode_put(node);
	return error;
}

static int
publish_file(const struct setup_context *context, const struct setup_file *file)
{
	char path[192];
	int length = snprintf(path, sizeof(path), "%s.pong-%llx",
	    file->path, (unsigned long long)mach_absolute_time());
	if (length < 0 || (size_t)length >= sizeof(path)) {
		return ENAMETOOLONG;
	}

	vnode_t node;
	int error = vnode_open(path, FWRITE | O_CREAT | O_EXCL | O_NOFOLLOW, 0600, 0, &node, context->vfs);
	if (error) {
		return error;
	}
	if (!vnode_isreg(node) || vnode_mount(node) != context->mount) {
		error = EINVAL;
	}
	if (!error && file->after_size) {
		int remaining;
		error = vn_rdwr(UIO_WRITE, node, (caddr_t)(uintptr_t)file->after, (int)file->after_size, 0,
		    UIO_SYSSPACE, IO_NOAUTH | IO_UNIT, vfs_context_ucred(context->vfs), &remaining, context->process);
		if (!error && remaining) {
			error = EIO;
		}
	}
	if (!error) {
		struct vnode_attr attr;
		VATTR_INIT(&attr);
		VATTR_SET(&attr, va_uid, file->owner);
		VATTR_SET(&attr, va_gid, file->group);
		VATTR_SET(&attr, va_mode, file->mode);
		error = vnode_setattr(node, &attr, context->vfs);
	}
	if (!error) {
		error = VNOP_FSYNC(node, MNT_WAIT, context->vfs);
	}
	int close_error = vnode_close(node, FWRITE, context->vfs);
	error = error ? error : close_error;

	struct rename_args rename_request = { .from = context->scratch, .to = context->scratch + sizeof(path) };
	int32_t ignored;
	int copy_error = copyout(path, rename_request.from, (size_t)length + 1);
	if (!error) {
		error = copy_error;
	}
	if (!error) {
		error = copyout(file->path, rename_request.to, strlen(file->path) + 1);
	}
	if (!error) {
		error = rename(context->process, &rename_request, &ignored);
	}
	if (error && !copy_error) {
		struct unlink_args remove_request = { .path = rename_request.from };
		(void)unlink(context->process, &remove_request, &ignored);
	}
	return error;
}

void
pong_macos_setup_account(proc_t process, user_addr_t scratch, vnode_t root)
{
	unsigned enabled = 0, persistent = 0;
	if (!PE_parse_boot_argn("pong_setup_account", &enabled, sizeof(enabled)) || enabled != 1 ||
	    !PE_parse_boot_argn("pong_data_require_persist", &persistent, sizeof(persistent)) || persistent != 1) {
		return;
	}
	struct setup_context context = { process, vfs_context_current(), vnode_mount(root), scratch + 0xb00 };
	bool write_needed[sizeof(setup_files) / sizeof(setup_files[0])] = {};
	const char *stage = "existing users";
	int error = check_local_users(&context);
	for (size_t index = 0; !error && index < sizeof(write_needed) / sizeof(write_needed[0]); ++index) {
		stage = setup_files[index].path;
		error = file_status(&context, &setup_files[index], &write_needed[index]);
	}
	static const struct {
		const char *path;
		mode_t mode;
	} homes[] = {
		{ TEST_HOME, 0750 },
		{ TEST_HOME "/Desktop", 0700 },
		{ TEST_HOME "/Documents", 0700 },
		{ TEST_HOME "/Downloads", 0700 },
		{ TEST_HOME "/Library", 0700 },
		{ TEST_HOME "/Library/Preferences", 0755 },
	};
	for (size_t index = 0; !error && index < sizeof(homes) / sizeof(homes[0]); ++index) {
		stage = homes[index].path;
		error = setup_directory(&context, homes[index].path, homes[index].mode);
	}
	for (size_t index = 0; !error && index < sizeof(write_needed) / sizeof(write_needed[0]); ++index) {
		if (write_needed[index]) {
			stage = setup_files[index].path;
			error = publish_file(&context, &setup_files[index]);
		}
	}
	if (!error) {
		stage = "APFS sync";
		error = VFS_SYNC(context.mount, MNT_WAIT, context.vfs);
	}
	if (error) {
		printf("Pong Setup Account: stopped at %s, error=%d\n", stage, error);
	} else {
		printf("Pong Setup Account: persistent account and Setup marker ready\n");
	}
}
