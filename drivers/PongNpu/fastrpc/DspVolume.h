/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Copyright (c) 2026, Leo Zhang. All rights reserved. */
/* Read-only FAT16/FAT32, ext4 and uncompressed EROFS volume reader over a byte-read callback for dsp_a / dsp_b.
 * Every on-disk field is treated as untrusted: offsets, lengths, extent/indirect depths and symlink hops are bounded,
 * and scratch buffers live inside DspVolume on the heap so every function frame stays under PianoFastrpc's 384 B limit. */
#ifndef PIANO_FASTRPC_DSP_VOLUME_H
#define PIANO_FASTRPC_DSP_VOLUME_H

#include <stddef.h>
#include <stdint.h>
#include "FatVolume.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    DspFsNone = 0,
    DspFsFat = 1,
    DspFsExt4 = 2,
    DspFsErofs = 3,
};

enum {
    DspVolOk = 0,
    DspVolReadError = -1,
    DspVolNotSupported = -2,
    DspVolNotFound = -3,
    DspVolNotDirectory = -4,
    DspVolIsDirectory = -5,
    DspVolDamaged = -6,
    DspVolRange = -7,
};

typedef struct {
    uint32_t block_bytes;
    uint32_t first_data_block;
    uint32_t blocks_per_group;
    uint32_t inodes_count;
    uint32_t inodes_per_group;
    uint32_t inode_size;
    uint32_t desc_size;
    uint32_t incompat;
    uint32_t first_meta_bg;
    uint64_t blocks_count;
    uint64_t gdt_offset;
} DspExt4Volume;

typedef struct {
    uint8_t blkszbits;
    uint32_t block_bytes;
    uint64_t blocks;
    uint64_t meta_offset;
    uint64_t root_nid;
} DspErofsVolume;

typedef struct {
    FatRead read;
    void *context;
    uint64_t size;
    uint8_t kind;
    union {
        FatVolume fat;
        DspExt4Volume ext4;
        DspErofsVolume erofs;
    } u;
    uint64_t cached_offset;
    uint32_t cached_len;
    uint8_t scratch[4096];
    uint8_t inode_buf[128];
    char link_buf[192];
    char path_buf[192];
} DspVolume;

typedef struct {
    uint8_t kind;
    uint64_t size;
    union {
        FatFile fat;
        struct {
            uint32_t ino;
            uint32_t flags;
            uint8_t iblock[60];
        } ext4;
        struct {
            uint8_t layout;
            uint32_t raw_blkaddr;
            uint64_t inline_offset;
        } erofs;
    } u;
} DspVolumeFile;

int dsp_volume_mount(DspVolume *v, uint64_t size, FatRead read, void *context);
const char *dsp_volume_kind_name(uint8_t kind);
int dsp_volume_open(DspVolume *v, const char *path, DspVolumeFile *file);
int dsp_volume_read(DspVolume *v, const DspVolumeFile *file, uint64_t offset, void *to, size_t length);

#ifdef __cplusplus
}
#endif
#endif
