/* SPDX-License-Identifier: GPL-2.0-only */
/* SM8475/Pong inputs from its factory DT and Nothing's waipio/Iris2 driver.
 * These describe the physical platform, not successful firmware ownership.
 * QcomIris's queues/packet writer are reused at the native kernel boundary.
 */
#ifndef PONG_IRIS_PLATFORM_H
#define PONG_IRIS_PLATFORM_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define PONG_IRIS_BASE UINT64_C(0x0aa00000)
#define PONG_IRIS_BYTES UINT64_C(0x000f0000)
#define PONG_IRIS_INTID 206u
#define PONG_IRIS_PAS 9u
#define PONG_IRIS_FIRMWARE_BASE UINT64_C(0x9fd00000)
#define PONG_IRIS_FIRMWARE_BYTES UINT64_C(0x700000)
#define PONG_IRIS_FIRMWARE_NAME "vpu20_4v"
#define PONG_IRIS_NS_SID 0x2180u
#define PONG_IRIS_PIXEL_SID 0x2187u
#define PONG_IRIS_SID_MASK 0x400u
#define PONG_IRIS_NS_IOVA_BASE UINT64_C(0x25800000)
#define PONG_IRIS_NS_IOVA_BYTES UINT64_C(0xba800000)
#define PONG_IRIS_PIXEL_IOVA_BASE UINT64_C(0x100000)
#define PONG_IRIS_PIXEL_IOVA_BYTES UINT64_C(0xdff00000)
/* Returns a real wire command only; sending it and matching firmware ACKs
 * belongs to the actual powered core/queue owner. No decoder is published. */
uint32_t pong_iris_system_init(uint8_t *,uint32_t,uint32_t *,uint32_t *);
bool pong_iris_iova_range(bool pixel,uint64_t address,uint64_t bytes);
#endif
