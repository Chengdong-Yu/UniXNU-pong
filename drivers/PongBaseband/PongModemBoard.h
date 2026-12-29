/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#ifndef PONG_MODEM_BOARD_H
#define PONG_MODEM_BOARD_H

#include "CellularBoard.h"

#ifdef __cplusplus
extern "C" {
#endif

const CellularBoardConfig *pong_modem_board_config(void);
const CellularModemOps *pong_modem_board_ops(void);
bool pong_cellular_macos_start(void);

#ifdef __cplusplus
}
#endif

#endif /* PONG_MODEM_BOARD_H */
