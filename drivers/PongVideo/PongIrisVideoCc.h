/* SPDX-License-Identifier: GPL-2.0-only */
/* SM8475 (CAPE) VideoCC + GCC video clocks & GDSCs.
 * Verified against Linux v7.3.3 drivers/clk/qcom/videocc-sm8450.c,
 * drivers/clk/qcom/gcc-sm8450.c, drivers/clk/qcom/clk-alpha-pll.c,
 * drivers/clk/qcom/gdsc.c, and Pong's /soc/clock-controller@aaf0000 DTB.
 */
#ifndef PONG_IRIS_VIDEO_CC_H
#define PONG_IRIS_VIDEO_CC_H

#include <stdint.h>

enum {
    kPongGccBase              = 0x00100000u,
    kPongGccSize              = 0x00100000u,
    kPongGccVideoBcr          = 0x42000u,
    kPongGccVideoAhbClk       = 0x42004u,
    kPongGccVideoAxi0Clk      = 0x42018u, /* bit0=en, bit1=hwcg, bit2=ares, BRANCH_HALT_SKIP */
    kPongGccVideoXoClk        = 0x42028u,

    kPongVideoCcBase          = 0x0aaf0000u,
    kPongVideoCcSize          = 0x00010000u,

    /* CLK_ALPHA_PLL_TYPE_LUCID_OLE (SM8475 video_cc_pll0) */
    kPongVideoPll0Base        = 0x0000u,
    kPongPllMode              = 0x00u,
    kPongPllOpmode            = 0x04u,
    kPongPllState             = 0x08u,
    kPongPllStatus            = 0x0cu,
    kPongPllLVal              = 0x10u,
    kPongPllAlphaVal          = 0x14u,
    kPongPllUserCtl           = 0x18u,
    kPongPllUserCtlU          = 0x1cu,
    kPongPllConfigCtl         = 0x20u,
    kPongPllConfigCtlU        = 0x24u,
    kPongPllConfigCtlU1       = 0x28u,
    kPongPllTestCtl           = 0x2cu,
    kPongPllTestCtlU          = 0x30u,
    kPongPllTestCtlU1         = 0x34u,
    kPongPllTestCtlU2         = 0x38u,

    kPongPllOutCtrl           = 1u << 0,
    kPongPllResetN            = 1u << 2,
    kPongPllLockDet           = 1u << 31,
    kPongPllStandby           = 0x0u,
    kPongPllRun               = 0x1u,
    kPongPllOutMask           = 0x7u,
    kPongPllVoteRun           = 1u << 21, /* LUCID_EVO_ENABLE_VOTE_RUN */
    kPongTrionCalVal          = 0x44u,

    /* video_cc_mvs0_clk_src + dividers + branches + GDSCs + BCRs */
    kPongVideoMvs0CmdRcgr     = 0x8000u,
    kPongVideoMvs0CfgRcgr     = 0x8004u,
    kPongVideoMvs0cBcr        = 0x8048u,
    kPongVideoMvs0cGdsc       = 0x804cu,
    kPongVideoMvs0cClk        = 0x8064u, /* bit0=en, bit2=ares, BRANCH_HALT */
    kPongVideoMvs0cDiv2       = 0x806cu,
    kPongVideoMvs0Bcr         = 0x8098u,
    kPongVideoMvs0Gdsc        = 0x809cu, /* HW_CTRL_TRIGGER | RETAIN_FF_ENABLE */
    kPongVideoMvs0Clk         = 0x80b0u, /* bit0=en, bit1=hwcg, BRANCH_HALT_SKIP */
    kPongVideoMvs0Div         = 0x80b8u,
    kPongVideoInterfaceBcr    = 0x80e0u,
    kPongVideoAhbClk          = 0x80e4u,
    kPongVideoXoClk           = 0x8114u,
    kPongVideoSleepClk        = 0x8130u,

    /* GDSC bits */
    kPongGdscSwCollapse       = 1u << 0,
    kPongGdscHwCtrl           = 1u << 1,
    kPongGdscRetainFf         = 1u << 11,
    kPongGdscClkDisShift      = 12u,
    kPongGdscEnFewShift       = 16u,
    kPongGdscEnRestShift      = 20u,
    kPongGdscWaitMask         = (0xfu << 12) | (0xfu << 16) | (0xfu << 20),
    kPongGdscPwrOn            = 1u << 31,

    /* Iris 2 MMIO (0x0aa00000, size 0x000f0000) */
    kPongIrisBase             = 0x0aa00000u,
    kPongIrisSize             = 0x000f0000u,
    kPongIrisCtrlInit         = 0xa0048u,
    kPongIrisCtrlStatus       = 0xa004cu,
    kPongIrisQtblInfo         = 0xa0050u,
    kPongIrisQtblAddr         = 0xa0054u,
    kPongIrisSciaCmdArg3      = 0xa0058u,
    kPongIrisSfrAddr          = 0xa005cu,
    kPongIrisUcRegionAddr     = 0xa0064u,
    kPongIrisUcRegionSize     = 0xa0068u,
    kPongIrisA2hSoftIntClr    = 0xa001cu,
    kPongIrisH2xSoftIntEn     = 0xa0148u,
    kPongIrisCpuIcSoftInt     = 0xa0150u,
    kPongIrisX2Rpmh           = 0xa0168u,
    kPongIrisWrapIntrStatus   = 0xb000cu,
    kPongIrisWrapIntrMask     = 0xb0010u,
    kPongIrisWrapDbgLpiCtl    = 0xb0054u,
    kPongIrisWrapDbgLpiSts    = 0xb0058u,
    kPongIrisWrapCpuNocCtl    = 0xb005cu,
    kPongIrisWrapCpuNocSts    = 0xb0060u,
    kPongIrisWrapCoreClkCfg   = 0xb0088u, /* qcom,reg-presets = <0xb0088 0x00 0x11> */
    kPongIrisTzCpuStatus      = 0xc0010u,
    kPongIrisTzCtlAxiClkCfg   = 0xc0014u,
    kPongIrisTzQns4Reset      = 0xc0018u,
    kPongIrisAonNocLpiCtl     = 0xe0000u,
    kPongIrisAonNocLpiSts     = 0xe0004u,

    kPongIrisCtrlErrMask      = 0xfeu,
    kPongIrisCtrlPcReady      = 0x100u,
    kPongIrisCtrlIdleMsg      = 0x40000000u,
    kPongIrisIntrA2h          = 1u << 2,
    kPongIrisIntrA2hWd        = 1u << 3,

    /* Board resources from Pong DTB */
    kPongIrisPasId            = 9u,
    kPongIrisIntid            = 206u, /* SPI 0xae (174) + 32 */
    kPongIrisCarveoutBase     = 0x9fd00000u,
    kPongIrisCarveoutSize     = 0x00700000u,
    kPongIrisNsSid            = 0x2180u,
    kPongIrisPixelSid         = 0x2187u,
    kPongIrisSidMask          = 0x400u,
    kPongIrisNsIovaBase       = 0x25800000u,
    kPongIrisNsIovaSize       = 0xba800000u,
    kPongIrisSmmuBase         = 0x15000000u,
    kPongIrisSmmuSize         = 0x00100000u,
};

#endif
