/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Board-level SM8475 / Nothing Phone (2) AW20036 Glyph LED hardware backend. */
#ifndef PONG_AW20036_DEVICE_H
#define PONG_AW20036_DEVICE_H

#include "LedBacklightBoard.h"

#ifdef __cplusplus
extern "C" {
#endif

const LedBacklightBoardOps *pong_aw20036_board_ops(void);

#ifdef __cplusplus
}
#endif
#endif /* PONG_AW20036_DEVICE_H */
