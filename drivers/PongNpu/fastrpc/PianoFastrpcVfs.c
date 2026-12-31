/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#include "PianoFastrpcVfs.h"
#ifdef PF_VFS_HOST_TEST
#include "tests/vfs_shim.h"
#else
#include <sys/param.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/proc.h>
#include <sys/systm.h>
#include <sys/uio.h>
#include <sys/vnode.h>
#include <sys/kauth.h>
#endif

/* XNU's private VFS helper reads va_data_size without putting vnode_attr on this stack. */
extern int vnode_size(vnode_t vp, off_t *size, vfs_context_t ctx);

static int open_regular(const char *path, vnode_t *vp, vfs_context_t ctx)
{
    const int error = vnode_open(path, FREAD, 0, 0, vp, ctx);
    if (error || vnode_isreg(*vp)) return error;
    vnode_close(*vp, FREAD, ctx);
    return EFTYPE;
}

int pf_vfs_size(const char *path, uint64_t *size)
{
    vfs_context_t ctx = vfs_context_kernel();
    vnode_t vp;
    int error = open_regular(path, &vp, ctx);
    if (error) return error;

    off_t bytes;
    error = vnode_size(vp, &bytes, ctx);
    if (!error && bytes < 0) error = EFTYPE;
    if (!error) *size = (uint64_t)bytes;
    const int close_error = vnode_close(vp, FREAD, ctx);
    return error ? error : close_error;
}

int pf_vfs_read(const char *path, uint64_t offset, void *dst, uint32_t length)
{
    if (!length) return 0;
    if (length > INT32_MAX || offset > INT64_MAX - (uint64_t)length) return EINVAL;
    vfs_context_t ctx = vfs_context_kernel();
    vnode_t vp;
    int error = open_regular(path, &vp, ctx);
    if (error) return error;

    uint8_t *out = dst;
    while (length) {
        const int want = (int)length;
        int resid = want;
        error = vn_rdwr(UIO_READ, vp, (void *)out, want, (off_t)offset, UIO_SYSSPACE, IO_NOAUTH,
                        vfs_context_ucred(ctx), &resid, vfs_context_proc(ctx));
        if (error) break;
        if (resid < 0 || resid >= want) {
            error = EIO;
            break;
        }
        const uint32_t done = (uint32_t)(want - resid);
        out += done;
        offset += done;
        length -= done;
    }
    const int close_error = vnode_close(vp, FREAD, ctx);
    return error ? error : close_error;
}
