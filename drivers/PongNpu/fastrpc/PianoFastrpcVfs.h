/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#ifndef PIANO_FASTRPC_VFS_H
#define PIANO_FASTRPC_VFS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Read-only operations. Each releases its vnode before returning, including on error. */
int pf_vfs_size(const char *path, uint64_t *size);
int pf_vfs_read(const char *path, uint64_t offset, void *dst, uint32_t length);

#ifdef __cplusplus
}
#endif
#endif
