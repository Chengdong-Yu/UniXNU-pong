/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Copyright (c) 2026, Leo Zhang. All rights reserved. */
/* Read-only FAT16/FAT32, ext4 and uncompressed EROFS volume reader for dsp_a / dsp_b; see DspVolume.h. */
#include "DspVolume.h"
#include <string.h>

#define EXT4_SUPER_MAGIC 0xEF53u
#define EXT4_EXT_MAGIC 0xF30Au
#define EXT4_INCOMPAT_COMPRESSION 0x0001u
#define EXT4_INCOMPAT_JOURNAL_DEV 0x0008u
#define EXT4_INCOMPAT_META_BG 0x0010u
#define EXT4_INCOMPAT_64BIT 0x0080u
#define EXT4_INCOMPAT_LARGEDIR 0x4000u
#define EXT4_INCOMPAT_ENCRYPT 0x10000u
#define EXT4_EXTENTS_FL 0x00080000u
#define EXT4_INLINE_DATA_FL 0x10000000u

#define EROFS_SUPER_MAGIC_V1 0xE0F5E1E2u
#define EROFS_INCOMPAT_48BIT 0x00000040u
#define EROFS_LAYOUT_FLAT_PLAIN 0u
#define EROFS_LAYOUT_FLAT_INLINE 2u

#define DSP_S_IFMT 0xF000u
#define DSP_S_IFDIR 0x4000u
#define DSP_S_IFREG 0x8000u
#define DSP_S_IFLNK 0xA000u
#define DSP_MAX_SYMLINKS 8u

static uint16_t dv_u16(const uint8_t *p) {
    return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8));
}

static uint32_t dv_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t dv_u64(const uint8_t *p) {
    return (uint64_t)dv_u32(p) | ((uint64_t)dv_u32(p + 4) << 32);
}

const char *dsp_volume_kind_name(uint8_t kind) {
    switch (kind) {
    case DspFsFat: return "fat";
    case DspFsExt4: return "ext4";
    case DspFsErofs: return "erofs";
    default: return "none";
    }
}

static int dv_read(const DspVolume *v, uint64_t offset, void *dst, size_t len) {
    if (offset > v->size || len > v->size - offset) return DspVolDamaged;
    if (!len) return DspVolOk;
    return v->read(v->context, offset, dst, len) ? DspVolReadError : DspVolOk;
}

static int dv_cache(DspVolume *v, uint64_t offset, uint32_t len) {
    if (len > sizeof v->scratch) return DspVolDamaged;
    if (v->cached_offset == offset && v->cached_len == len) return DspVolOk;
    v->cached_offset = UINT64_MAX;
    v->cached_len = 0;
    const int rc = dv_read(v, offset, v->scratch, len);
    if (rc) return rc;
    v->cached_offset = offset;
    v->cached_len = len;
    return DspVolOk;
}

/* ---- ext4 ---- */
typedef struct {
    uint16_t mode;
    uint32_t flags;
    uint32_t blocks_lo;
    uint64_t size;
    uint8_t iblock[60];
} Ext4Inode;

static int ext4_mount(DspVolume *v) {
    if (v->size < 2048u) return DspVolNotSupported;
    const int rc = dv_cache(v, 1024u, 1024u);
    if (rc) return rc == DspVolDamaged ? DspVolNotSupported : rc;
    const uint8_t *sb = v->scratch;
    if (dv_u16(sb + 0x38) != EXT4_SUPER_MAGIC) return DspVolNotSupported;

    const uint32_t log_blk = dv_u32(sb + 0x18);
    if (log_blk > 2u) return DspVolNotSupported;
    const uint32_t block_bytes = 1024u << log_blk;
    const uint32_t first_data = dv_u32(sb + 0x14);
    if (first_data != (block_bytes == 1024u ? 1u : 0u)) return DspVolDamaged;

    const uint32_t inodes_count = dv_u32(sb + 0x00);
    const uint32_t blocks_per_group = dv_u32(sb + 0x20);
    const uint32_t inodes_per_group = dv_u32(sb + 0x28);
    if (inodes_count < 2u || !blocks_per_group || !inodes_per_group) return DspVolDamaged;

    const uint32_t rev = dv_u32(sb + 0x4C);
    const uint32_t inode_size = rev == 0u ? 128u : (uint32_t)dv_u16(sb + 0x58);
    if (inode_size < 128u || inode_size > block_bytes || (inode_size & (inode_size - 1u)) != 0u) return DspVolDamaged;

    const uint32_t incompat = dv_u32(sb + 0x60);
    if (incompat & (EXT4_INCOMPAT_COMPRESSION | EXT4_INCOMPAT_JOURNAL_DEV | EXT4_INCOMPAT_ENCRYPT))
        return DspVolNotSupported;

    const uint64_t blocks_count = (uint64_t)dv_u32(sb + 0x04) |
                                  ((incompat & EXT4_INCOMPAT_64BIT) ? ((uint64_t)dv_u32(sb + 0x150) << 32) : 0ull);
    if (blocks_count < 2u || blocks_count > UINT64_MAX / block_bytes) return DspVolDamaged;

    uint32_t desc_size = (incompat & EXT4_INCOMPAT_64BIT) ? (uint32_t)dv_u16(sb + 0xFE) : 32u;
    if (!desc_size) desc_size = 32u;
    if (desc_size < 32u || desc_size > block_bytes || (block_bytes % desc_size) != 0u) return DspVolDamaged;

    DspExt4Volume *e = &v->u.ext4;
    e->block_bytes = block_bytes;
    e->first_data_block = first_data;
    e->blocks_per_group = blocks_per_group;
    e->inodes_count = inodes_count;
    e->inodes_per_group = inodes_per_group;
    e->inode_size = inode_size;
    e->desc_size = desc_size;
    e->incompat = incompat;
    e->first_meta_bg = dv_u32(sb + 0x104);
    e->blocks_count = blocks_count;
    e->gdt_offset = (uint64_t)(first_data + 1u) * block_bytes;
    v->kind = DspFsExt4;
    return DspVolOk;
}

static uint64_t ext4_gd_offset(const DspExt4Volume *e, uint32_t group) {
    const uint32_t descs_per_block = e->block_bytes / e->desc_size;
    if ((e->incompat & EXT4_INCOMPAT_META_BG) && (group / descs_per_block) >= e->first_meta_bg) {
        const uint64_t meta_grp = (uint64_t)(group / descs_per_block) * e->blocks_per_group + e->first_data_block;
        return meta_grp * e->block_bytes + (uint64_t)(group % descs_per_block) * e->desc_size;
    }
    return e->gdt_offset + (uint64_t)group * e->desc_size;
}

static int ext4_load_inode(DspVolume *v, uint32_t ino, Ext4Inode *out) {
    const DspExt4Volume *e = &v->u.ext4;
    if (ino < 2u || ino > e->inodes_count) return DspVolDamaged;
    const uint32_t group = (ino - 1u) / e->inodes_per_group;
    const uint32_t idx = (ino - 1u) % e->inodes_per_group;
    const uint32_t gd_read = e->desc_size < 64u ? 32u : 64u;
    int rc = dv_read(v, ext4_gd_offset(e, group), v->inode_buf, gd_read);
    if (rc) return rc;

    uint64_t itable = dv_u32(v->inode_buf + 0x08);
    if ((e->incompat & EXT4_INCOMPAT_64BIT) && e->desc_size >= 64u)
        itable |= (uint64_t)dv_u32(v->inode_buf + 0x28) << 32;
    if (!itable || itable >= e->blocks_count) return DspVolDamaged;

    const uint64_t base = itable * e->block_bytes;
    const uint64_t off = (uint64_t)idx * e->inode_size;
    if (off > UINT64_MAX - base) return DspVolDamaged;
    rc = dv_read(v, base + off, v->inode_buf, 128u);
    if (rc) return rc;

    out->mode = dv_u16(v->inode_buf + 0x00);
    out->flags = dv_u32(v->inode_buf + 0x20);
    out->blocks_lo = dv_u32(v->inode_buf + 0x1C);
    if (out->flags & EXT4_INLINE_DATA_FL) return DspVolNotSupported;

    const uint16_t ftype = out->mode & DSP_S_IFMT;
    uint64_t size = dv_u32(v->inode_buf + 0x04);
    if (ftype == DSP_S_IFREG || (ftype == DSP_S_IFDIR && (e->incompat & EXT4_INCOMPAT_LARGEDIR)))
        size |= (uint64_t)dv_u32(v->inode_buf + 0x6C) << 32;
    out->size = size;
    memcpy(out->iblock, v->inode_buf + 0x28, 60u);
    return DspVolOk;
}

static int ext4_map_extent(DspVolume *v, const uint8_t iblock[60], uint32_t lblk, uint64_t *pblk, uint32_t *run) {
    const DspExt4Volume *e = &v->u.ext4;
    const uint8_t *hdr = iblock;
    uint32_t cap = 60u;
    uint16_t prev_depth = 6u;

    for (unsigned step = 0; step < 6u; ++step) {
        if (dv_u16(hdr + 0) != EXT4_EXT_MAGIC) return DspVolDamaged;
        const uint16_t entries = dv_u16(hdr + 2);
        const uint16_t max_entries = dv_u16(hdr + 4);
        const uint16_t depth = dv_u16(hdr + 6);
        if (depth >= prev_depth || entries > max_entries || 12u + (uint32_t)max_entries * 12u > cap)
            return DspVolDamaged;

        if (depth == 0u) {
            uint32_t prev_end = 0;
            for (uint16_t i = 0; i < entries; ++i) {
                const uint8_t *ex = hdr + 12u + (uint32_t)i * 12u;
                const uint32_t ee_block = dv_u32(ex + 0);
                const uint16_t raw_len = dv_u16(ex + 4);
                if (!raw_len) return DspVolDamaged;
                const int unwritten = raw_len > 32768u;
                const uint32_t ee_len = unwritten ? (uint32_t)(raw_len - 32768u) : (uint32_t)raw_len;
                if (ee_len > UINT32_MAX - ee_block || (i > 0u && ee_block < prev_end)) return DspVolDamaged;
                prev_end = ee_block + ee_len;
                if (lblk < ee_block) {
                    *pblk = 0;
                    *run = ee_block - lblk;
                    return DspVolOk;
                }
                if (lblk - ee_block < ee_len) {
                    const uint32_t delta = lblk - ee_block;
                    *run = ee_len - delta;
                    if (unwritten) {
                        *pblk = 0;
                        return DspVolOk;
                    }
                    const uint64_t start = (uint64_t)dv_u32(ex + 8) | ((uint64_t)dv_u16(ex + 6) << 32);
                    if (!start || start >= e->blocks_count || delta >= e->blocks_count - start ||
                        *run > e->blocks_count - start - delta)
                        return DspVolDamaged;
                    *pblk = start + delta;
                    return DspVolOk;
                }
            }
            *pblk = 0;
            *run = 1u;
            return DspVolOk;
        }

        if (!entries || lblk < dv_u32(hdr + 12u)) {
            *pblk = 0;
            *run = entries ? (dv_u32(hdr + 12u) - lblk) : 1u;
            return DspVolOk;
        }
        uint16_t pick = 0;
        for (uint16_t i = 1; i < entries; ++i) {
            if (dv_u32(hdr + 12u + (uint32_t)i * 12u) <= lblk) pick = i;
            else break;
        }
        const uint8_t *ix = hdr + 12u + (uint32_t)pick * 12u;
        const uint64_t leaf = (uint64_t)dv_u32(ix + 4) | ((uint64_t)dv_u16(ix + 8) << 32);
        if (!leaf || leaf >= e->blocks_count) return DspVolDamaged;
        const int rc = dv_cache(v, leaf * e->block_bytes, e->block_bytes);
        if (rc) return rc;
        hdr = v->scratch;
        cap = e->block_bytes;
        prev_depth = depth;
    }
    return DspVolDamaged;
}

static int ext4_map_indirect(DspVolume *v, const uint8_t iblock[60], uint32_t lblk, uint64_t *pblk) {
    const DspExt4Volume *e = &v->u.ext4;
    const uint32_t ptrs = e->block_bytes / 4u;
    uint32_t idx[3];
    unsigned levels = 0;
    uint32_t root_blk = 0;

    if (lblk < 12u) {
        const uint32_t b = dv_u32(iblock + lblk * 4u);
        if (b >= e->blocks_count) return DspVolDamaged;
        *pblk = b;
        return DspVolOk;
    }
    lblk -= 12u;
    if (lblk < ptrs) {
        root_blk = dv_u32(iblock + 12u * 4u);
        idx[0] = lblk;
        levels = 1u;
    } else {
        lblk -= ptrs;
        const uint64_t p2 = (uint64_t)ptrs * ptrs;
        if ((uint64_t)lblk < p2) {
            root_blk = dv_u32(iblock + 13u * 4u);
            idx[0] = lblk / ptrs;
            idx[1] = lblk % ptrs;
            levels = 2u;
        } else {
            const uint64_t rem = (uint64_t)lblk - p2;
            const uint64_t p3 = p2 * ptrs;
            if (rem >= p3) return DspVolDamaged;
            root_blk = dv_u32(iblock + 14u * 4u);
            idx[0] = (uint32_t)(rem / p2);
            idx[1] = (uint32_t)((rem % p2) / ptrs);
            idx[2] = (uint32_t)(rem % ptrs);
            levels = 3u;
        }
    }

    uint32_t cur = root_blk;
    for (unsigned l = 0; l < levels; ++l) {
        if (!cur) {
            *pblk = 0;
            return DspVolOk;
        }
        if (cur >= e->blocks_count) return DspVolDamaged;
        const int rc = dv_cache(v, (uint64_t)cur * e->block_bytes, e->block_bytes);
        if (rc) return rc;
        cur = dv_u32(v->scratch + idx[l] * 4u);
    }
    if (cur >= e->blocks_count) return DspVolDamaged;
    *pblk = cur;
    return DspVolOk;
}

static __attribute__((noinline)) int ext4_read_data(DspVolume *v, uint32_t flags, const uint8_t iblock[60],
                                                    uint64_t file_size, uint64_t offset, void *to, size_t length) {
    if (offset > file_size || length > file_size - offset) return DspVolRange;
    const DspExt4Volume *e = &v->u.ext4;
    uint8_t *out = (uint8_t *)to;

    while (length) {
        const uint64_t lblk64 = offset / e->block_bytes;
        if (lblk64 > UINT32_MAX) return DspVolDamaged;
        const uint32_t lblk = (uint32_t)lblk64;
        const uint32_t within = (uint32_t)(offset % e->block_bytes);
        uint64_t pblk = 0;
        uint32_t run = 1u;
        const int rc = (flags & EXT4_EXTENTS_FL) ? ext4_map_extent(v, iblock, lblk, &pblk, &run)
                                                 : ext4_map_indirect(v, iblock, lblk, &pblk);
        if (rc) return rc;
        if (!run) return DspVolDamaged;

        const uint64_t span_max = (uint64_t)run * e->block_bytes - within;
        const size_t take = (uint64_t)length < span_max ? length : (size_t)span_max;
        if (!pblk) {
            memset(out, 0, take);
        } else {
            const int rrc = dv_read(v, pblk * e->block_bytes + within, out, take);
            if (rrc) return rrc;
        }
        out += take;
        offset += take;
        length -= take;
    }
    return DspVolOk;
}

static int ext4_dir_lookup(DspVolume *v, const Ext4Inode *dir, const char *name, size_t name_len, uint32_t *child_ino) {
    const DspExt4Volume *e = &v->u.ext4;
    if ((dir->mode & DSP_S_IFMT) != DSP_S_IFDIR) return DspVolNotDirectory;
    if (dir->size > 64ull * 1024u * 1024u) return DspVolDamaged;
    const uint32_t nblocks = (uint32_t)(dir->size / e->block_bytes);

    for (uint32_t b = 0; b < nblocks; ++b) {
        uint64_t pblk = 0;
        uint32_t run = 1u;
        int rc = (dir->flags & EXT4_EXTENTS_FL) ? ext4_map_extent(v, dir->iblock, b, &pblk, &run)
                                                : ext4_map_indirect(v, dir->iblock, b, &pblk);
        if (rc) return rc;
        if (!pblk) continue;
        rc = dv_cache(v, pblk * e->block_bytes, e->block_bytes);
        if (rc) return rc;

        uint32_t off = 0;
        while (off + 8u <= e->block_bytes) {
            const uint8_t *de = v->scratch + off;
            const uint32_t ino = dv_u32(de + 0);
            const uint16_t rec_len = dv_u16(de + 4);
            const uint8_t nlen = de[6];
            const uint8_t ftype = de[7];
            if (rec_len < 8u || (rec_len & 3u) != 0u || off + rec_len > e->block_bytes) return DspVolDamaged;
            if (ftype != 0xDEu && ino != 0u) {
                if (8u + (uint32_t)nlen > rec_len) return DspVolDamaged;
                if (nlen == name_len && !memcmp(de + 8u, name, name_len)) {
                    *child_ino = ino;
                    return DspVolOk;
                }
            }
            off += rec_len;
        }
    }
    return DspVolNotFound;
}

static int ext4_read_symlink(DspVolume *v, const Ext4Inode *lnk) {
    if (!lnk->size || lnk->size >= sizeof v->link_buf) return DspVolDamaged;
    const size_t n = (size_t)lnk->size;
    if (n < 60u && !(lnk->flags & EXT4_EXTENTS_FL) && lnk->blocks_lo == 0u) {
        memcpy(v->link_buf, lnk->iblock, n);
    } else {
        const int rc = ext4_read_data(v, lnk->flags, lnk->iblock, lnk->size, 0, v->link_buf, n);
        if (rc) return rc;
    }
    for (size_t i = 0; i < n; ++i) if (!v->link_buf[i]) return DspVolDamaged;
    v->link_buf[n] = '\0';
    return DspVolOk;
}

/* ---- EROFS ---- */
typedef struct {
    uint16_t mode;
    uint8_t layout;
    uint32_t raw_blkaddr;
    uint64_t size;
    uint64_t inline_offset;
} ErofsInode;

static int erofs_mount(DspVolume *v) {
    if (v->size < 1152u) return DspVolNotSupported;
    const int rc = dv_cache(v, 1024u, 128u);
    if (rc) return rc == DspVolDamaged ? DspVolNotSupported : rc;
    const uint8_t *sb = v->scratch;
    if (dv_u32(sb + 0x00) != EROFS_SUPER_MAGIC_V1) return DspVolNotSupported;

    const uint8_t blkszbits = sb[0x0C];
    if (blkszbits < 9u || blkszbits > 12u) return DspVolNotSupported;
    const uint32_t block_bytes = 1u << blkszbits;
    const uint32_t incompat = dv_u32(sb + 0x34);
    uint64_t root_nid = dv_u16(sb + 0x0E);
    if (!root_nid && (incompat & EROFS_INCOMPAT_48BIT)) root_nid = dv_u64(sb + 0x58);

    const uint64_t blocks = dv_u32(sb + 0x24);
    const uint64_t meta_blkaddr = dv_u32(sb + 0x28);
    if (!blocks || blocks > (UINT64_MAX >> blkszbits) || meta_blkaddr >= blocks) return DspVolDamaged;

    DspErofsVolume *er = &v->u.erofs;
    er->blkszbits = blkszbits;
    er->block_bytes = block_bytes;
    er->blocks = blocks;
    er->meta_offset = meta_blkaddr << blkszbits;
    er->root_nid = root_nid;
    v->kind = DspFsErofs;
    return DspVolOk;
}

static int erofs_load_inode(DspVolume *v, uint64_t nid, ErofsInode *out) {
    const DspErofsVolume *er = &v->u.erofs;
    if (nid > (UINT64_MAX >> 5)) return DspVolDamaged;
    const uint64_t byte_off = nid << 5;
    if (byte_off > UINT64_MAX - er->meta_offset) return DspVolDamaged;
    const uint64_t ino_off = er->meta_offset + byte_off;

    int rc = dv_read(v, ino_off, v->inode_buf, 32u);
    if (rc) return rc;
    const uint16_t fmt = dv_u16(v->inode_buf + 0x00);
    const uint8_t ver = (uint8_t)(fmt & 1u);
    const uint8_t layout = (uint8_t)((fmt >> 1) & 7u);
    if (layout != EROFS_LAYOUT_FLAT_PLAIN && layout != EROFS_LAYOUT_FLAT_INLINE)
        return DspVolNotSupported;

    const uint16_t xattr_icount = dv_u16(v->inode_buf + 0x02);
    const uint32_t xattr_bytes = xattr_icount ? (12u + 4u * ((uint32_t)xattr_icount - 1u)) : 0u;
    uint32_t hdr_bytes = 32u;
    out->mode = dv_u16(v->inode_buf + 0x04);
    out->layout = layout;
    out->raw_blkaddr = dv_u32(v->inode_buf + 0x10);
    if (ver == 0u) {
        out->size = dv_u32(v->inode_buf + 0x08);
    } else {
        rc = dv_read(v, ino_off + 32u, v->inode_buf + 32u, 32u);
        if (rc) return rc;
        out->size = dv_u64(v->inode_buf + 0x08);
        hdr_bytes = 64u;
    }
    if (hdr_bytes + xattr_bytes > UINT64_MAX - ino_off) return DspVolDamaged;
    out->inline_offset = ino_off + hdr_bytes + xattr_bytes;

    const uint64_t full_blks = layout == EROFS_LAYOUT_FLAT_INLINE
                                   ? (out->size >> er->blkszbits)
                                   : ((out->size + er->block_bytes - 1u) >> er->blkszbits);
    if (full_blks > 0u) {
        if ((uint64_t)out->raw_blkaddr >= er->blocks || full_blks > er->blocks - out->raw_blkaddr)
            return DspVolDamaged;
    }
    if (layout == EROFS_LAYOUT_FLAT_INLINE) {
        const uint64_t tail = out->size & (er->block_bytes - 1u);
        if (tail > 0u && (out->inline_offset > v->size || tail > v->size - out->inline_offset))
            return DspVolDamaged;
    }
    return DspVolOk;
}

static __attribute__((noinline)) int erofs_read_data(const DspVolume *v, uint8_t layout, uint32_t raw_blkaddr,
                                                     uint64_t inline_offset, uint64_t file_size, uint64_t offset,
                                                     void *to, size_t length) {
    if (offset > file_size || length > file_size - offset) return DspVolRange;
    if (!length) return DspVolOk;
    const DspErofsVolume *er = &v->u.erofs;
    uint8_t *out = (uint8_t *)to;
    const uint64_t full_bytes = (layout == EROFS_LAYOUT_FLAT_INLINE)
                                    ? (file_size & ~(uint64_t)(er->block_bytes - 1u))
                                    : file_size;

    if (offset < full_bytes) {
        const uint64_t avail = full_bytes - offset;
        const size_t take = (uint64_t)length < avail ? length : (size_t)avail;
        const uint64_t disk_off = ((uint64_t)raw_blkaddr << er->blkszbits) + offset;
        const int rc = dv_read(v, disk_off, out, take);
        if (rc) return rc;
        out += take;
        offset += take;
        length -= take;
    }
    if (length) {
        const uint64_t tail_off = offset - full_bytes;
        if (tail_off > UINT64_MAX - inline_offset) return DspVolDamaged;
        const int rc = dv_read(v, inline_offset + tail_off, out, length);
        if (rc) return rc;
    }
    return DspVolOk;
}

static int erofs_dir_lookup(DspVolume *v, const ErofsInode *dir, const char *name, size_t name_len, uint64_t *child_nid) {
    const DspErofsVolume *er = &v->u.erofs;
    if ((dir->mode & DSP_S_IFMT) != DSP_S_IFDIR) return DspVolNotDirectory;
    if (dir->size > 64ull * 1024u * 1024u) return DspVolDamaged;
    const uint64_t nblocks = (dir->size + er->block_bytes - 1u) >> er->blkszbits;

    for (uint64_t b = 0; b < nblocks; ++b) {
        const uint64_t boff = b << er->blkszbits;
        const uint32_t blen = (dir->size - boff) < er->block_bytes ? (uint32_t)(dir->size - boff) : er->block_bytes;
        if (blen < 12u) return DspVolDamaged;
        v->cached_offset = UINT64_MAX;
        const int rc = erofs_read_data(v, dir->layout, dir->raw_blkaddr, dir->inline_offset, dir->size, boff, v->scratch, blen);
        if (rc) return rc;

        const uint16_t nameoff0 = dv_u16(v->scratch + 8u);
        if (nameoff0 < 12u || nameoff0 > blen || (nameoff0 % 12u) != 0u) return DspVolDamaged;
        const uint32_t count = nameoff0 / 12u;

        for (uint32_t k = 0; k < count; ++k) {
            const uint8_t *de = v->scratch + k * 12u;
            const uint64_t nid = dv_u64(de + 0u);
            const uint32_t start = dv_u16(de + 8u);
            uint32_t end = (k + 1u < count) ? (uint32_t)dv_u16(de + 12u + 8u) : blen;
            if (start < nameoff0 || start > end || end > blen) return DspVolDamaged;
            while (end > start && v->scratch[end - 1u] == '\0') --end;
            if ((size_t)(end - start) == name_len && !memcmp(v->scratch + start, name, name_len)) {
                *child_nid = nid;
                return DspVolOk;
            }
        }
    }
    return DspVolNotFound;
}

static int erofs_read_symlink(DspVolume *v, const ErofsInode *lnk) {
    if (!lnk->size || lnk->size >= sizeof v->link_buf) return DspVolDamaged;
    const size_t n = (size_t)lnk->size;
    const int rc = erofs_read_data(v, lnk->layout, lnk->raw_blkaddr, lnk->inline_offset, lnk->size, 0, v->link_buf, n);
    if (rc) return rc;
    for (size_t i = 0; i < n; ++i) if (!v->link_buf[i]) return DspVolDamaged;
    v->link_buf[n] = '\0';
    return DspVolOk;
}

/* ---- path resolution across ext4 and EROFS ---- */
static int dv_copy_path(DspVolume *v, const char *path) {
    if (!path) return DspVolNotFound;
    while (*path == '/') ++path;
    const size_t n = strlen(path);
    if (!n || n >= sizeof v->path_buf) return DspVolNotFound;
    memcpy(v->path_buf, path, n + 1u);
    return DspVolOk;
}

static int dv_splice_symlink(DspVolume *v, size_t rest_pos) {
    const char *src = v->link_buf;
    const int absolute = src[0] == '/';
    while (*src == '/') ++src;
    const size_t link_len = strlen(src);
    const size_t rest_len = strlen(v->path_buf + rest_pos);
    if ((!link_len && !rest_len) || link_len + rest_len >= sizeof v->path_buf) return DspVolDamaged;
    memmove(v->path_buf + link_len, v->path_buf + rest_pos, rest_len + 1u);
    memcpy(v->path_buf, src, link_len);
    return absolute ? 1 : 0;
}

static __attribute__((noinline)) int ext4_open_path(DspVolume *v, const char *path, DspVolumeFile *file) {
    int rc = dv_copy_path(v, path);
    if (rc) return rc;
    uint32_t cur_ino = 2u;
    Ext4Inode cur;
    rc = ext4_load_inode(v, cur_ino, &cur);
    if (rc) return rc;

    unsigned hops = 0;
    size_t pos = 0;
    int trailing_slash = 0;

    while (v->path_buf[pos]) {
        while (v->path_buf[pos] == '/') ++pos;
        if (!v->path_buf[pos]) {
            trailing_slash = 1;
            break;
        }
        size_t end = pos;
        while (v->path_buf[end] && v->path_buf[end] != '/') ++end;
        const size_t clen = end - pos;
        trailing_slash = v->path_buf[end] == '/';

        if (clen == 1u && v->path_buf[pos] == '.') {
            pos = end;
            continue;
        }
        uint32_t child_ino = 0;
        rc = ext4_dir_lookup(v, &cur, v->path_buf + pos, clen, &child_ino);
        if (rc) return rc;

        Ext4Inode child;
        rc = ext4_load_inode(v, child_ino, &child);
        if (rc) return rc;

        if ((child.mode & DSP_S_IFMT) == DSP_S_IFLNK) {
            if (++hops > DSP_MAX_SYMLINKS) return DspVolDamaged;
            rc = ext4_read_symlink(v, &child);
            if (rc) return rc;
            const int abs = dv_splice_symlink(v, end);
            if (abs < 0) return abs;
            if (abs > 0) {
                cur_ino = 2u;
                rc = ext4_load_inode(v, cur_ino, &cur);
                if (rc) return rc;
            }
            pos = 0;
            trailing_slash = 0;
            continue;
        }
        cur_ino = child_ino;
        cur = child;
        pos = end;
    }

    const uint16_t ftype = cur.mode & DSP_S_IFMT;
    if (trailing_slash && ftype != DSP_S_IFDIR) return DspVolNotDirectory;
    if (ftype == DSP_S_IFDIR) return DspVolIsDirectory;
    if (ftype != DSP_S_IFREG) return DspVolDamaged;

    file->kind = DspFsExt4;
    file->size = cur.size;
    file->u.ext4.ino = cur_ino;
    file->u.ext4.flags = cur.flags;
    memcpy(file->u.ext4.iblock, cur.iblock, 60u);
    return DspVolOk;
}

static __attribute__((noinline)) int erofs_open_path(DspVolume *v, const char *path, DspVolumeFile *file) {
    int rc = dv_copy_path(v, path);
    if (rc) return rc;
    uint64_t cur_nid = v->u.erofs.root_nid;
    ErofsInode cur;
    rc = erofs_load_inode(v, cur_nid, &cur);
    if (rc) return rc;

    unsigned hops = 0;
    size_t pos = 0;
    int trailing_slash = 0;

    while (v->path_buf[pos]) {
        while (v->path_buf[pos] == '/') ++pos;
        if (!v->path_buf[pos]) {
            trailing_slash = 1;
            break;
        }
        size_t end = pos;
        while (v->path_buf[end] && v->path_buf[end] != '/') ++end;
        const size_t clen = end - pos;
        trailing_slash = v->path_buf[end] == '/';

        if (clen == 1u && v->path_buf[pos] == '.') {
            pos = end;
            continue;
        }
        uint64_t child_nid = 0;
        rc = erofs_dir_lookup(v, &cur, v->path_buf + pos, clen, &child_nid);
        if (rc) return rc;

        ErofsInode child;
        rc = erofs_load_inode(v, child_nid, &child);
        if (rc) return rc;

        if ((child.mode & DSP_S_IFMT) == DSP_S_IFLNK) {
            if (++hops > DSP_MAX_SYMLINKS) return DspVolDamaged;
            rc = erofs_read_symlink(v, &child);
            if (rc) return rc;
            const int abs = dv_splice_symlink(v, end);
            if (abs < 0) return abs;
            if (abs > 0) {
                cur_nid = v->u.erofs.root_nid;
                rc = erofs_load_inode(v, cur_nid, &cur);
                if (rc) return rc;
            }
            pos = 0;
            trailing_slash = 0;
            continue;
        }
        cur_nid = child_nid;
        cur = child;
        pos = end;
    }

    const uint16_t ftype = cur.mode & DSP_S_IFMT;
    if (trailing_slash && ftype != DSP_S_IFDIR) return DspVolNotDirectory;
    if (ftype == DSP_S_IFDIR) return DspVolIsDirectory;
    if (ftype != DSP_S_IFREG) return DspVolDamaged;

    file->kind = DspFsErofs;
    file->size = cur.size;
    file->u.erofs.layout = cur.layout;
    file->u.erofs.raw_blkaddr = cur.raw_blkaddr;
    file->u.erofs.inline_offset = cur.inline_offset;
    return DspVolOk;
}

/* ---- public API ---- */
int dsp_volume_mount(DspVolume *v, uint64_t size, FatRead read, void *context) {
    if (!v || !read || !size) return DspVolNotSupported;
    memset(v, 0, sizeof *v);
    v->read = read;
    v->context = context;
    v->size = size;
    v->cached_offset = UINT64_MAX;

    if (!fat_mount(&v->u.fat, size, read, context)) {
        v->kind = DspFsFat;
        return DspVolOk;
    }
    int rc = ext4_mount(v);
    if (rc != DspVolNotSupported) return rc;
    return erofs_mount(v);
}

int dsp_volume_open(DspVolume *v, const char *path, DspVolumeFile *file) {
    if (!v || !path || !file) return DspVolNotFound;
    memset(file, 0, sizeof *file);
    switch (v->kind) {
    case DspFsFat: {
        const int rc = fat_open(&v->u.fat, path, &file->u.fat);
        if (rc) return rc;
        file->kind = DspFsFat;
        file->size = file->u.fat.size;
        return DspVolOk;
    }
    case DspFsExt4:
        return ext4_open_path(v, path, file);
    case DspFsErofs:
        return erofs_open_path(v, path, file);
    default:
        return DspVolNotSupported;
    }
}

int dsp_volume_read(DspVolume *v, const DspVolumeFile *file, uint64_t offset, void *to, size_t length) {
    if (!v || !file || (length && !to) || v->kind != file->kind) return DspVolDamaged;
    switch (v->kind) {
    case DspFsFat:
        return fat_read(&v->u.fat, &file->u.fat, offset, to, length);
    case DspFsExt4:
        return ext4_read_data(v, file->u.ext4.flags, file->u.ext4.iblock, file->size, offset, to, length);
    case DspFsErofs:
        return erofs_read_data(v, file->u.erofs.layout, file->u.erofs.raw_blkaddr, file->u.erofs.inline_offset,
                               file->size, offset, to, length);
    default:
        return DspVolNotSupported;
    }
}
