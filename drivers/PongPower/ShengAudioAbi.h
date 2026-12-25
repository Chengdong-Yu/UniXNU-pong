/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Interface between PongAudio kernel service and PongAudio.driver CoreAudio HAL plug-in.
 * Layout matches UniXNU-sheng package/ShengAudioAbi.h so ShengAudioMic.h / ShengAudioVolume.h
 * and the macOS AudioServerPlugIn share exact offsets, keeping Pong's class name and tail fields. */
#ifndef SHENG_AUDIO_ABI_H
#define SHENG_AUDIO_ABI_H
#include <stdint.h>

#define SHENG_AUDIO_CLASS "PongAudio"
#define SHENG_AUDIO_MAGIC 0x53484155u        /* 'SHAU' */
#define SHENG_AUDIO_VERSION 2u
#define SHENG_AUDIO_EFFECTS_PROPERTY 0x78736571u /* 'xseq' read-only 0 */
#define SHENG_AUDIO_RATE 48000u
#define SHENG_AUDIO_OUT_CHANNELS 2u
#define SHENG_AUDIO_IN_CHANNELS 1u
#define SHENG_AUDIO_PERIOD_FRAMES 480u        /* 10 ms */
#define SHENG_AUDIO_RING_FRAMES 65536u        /* room for 300ms lead and late HAL cycles */

enum {ShengAudioMemoryControl = 0, ShengAudioMemoryOutput = 1, ShengAudioMemoryInput = 2};
enum {ShengAudioStartOutput = 0, ShengAudioStopOutput = 1, ShengAudioStartInput = 2, ShengAudioStopInput = 3};
enum {ShengAudioSetHostClock = 4};
enum {
    ShengAudioOutputRunning = 1u << 0,
    ShengAudioInputRunning = 1u << 1,
    ShengAudioOutputReady = 1u << 2,
    ShengAudioInputReady = 1u << 3,
    ShengAudioNativeOutput = 1u << 4,
    ShengAudioOutputStartFailed = 1u << 5,
    ShengAudioOutputMuted = 1u << 6
};

typedef struct {
    uint32_t magic, version;
    uint32_t rate, out_channels, in_channels, period_frames, ring_frames, lead_frames;
    volatile uint32_t state;                 /* ShengAudio*Running / *Ready / *Muted bits */
    volatile uint32_t effects_mode;          /* Keep 0 */
    uint64_t ticks_per_frame_q32;            /* host ticks per frame, 32.32 fixed point */
    volatile uint64_t out_anchor_host, in_anchor_host;
    volatile uint64_t out_frames, in_frames; /* frames the service consumed / produced so far */
    volatile uint32_t out_late, in_late;     /* periods without fresh data */
    volatile uint32_t out_seq, in_seq;       /* incremented around anchor updates */
    volatile uint64_t out_written;           /* plug-in: sample time after last frame written */
    volatile uint64_t in_written;            /* service: sample time after last captured frame */
    volatile uint64_t out_written_host;      /* plug-in: host time of last write */
    volatile uint32_t out_holes;
    volatile uint32_t volume_gain_q24;
    volatile uint32_t in_lead_frames;
    volatile uint32_t zero_period_frames;
    volatile uint64_t out_consumed;
    volatile int32_t base_lead, drift_min, drift_max, play_resyncs;
    volatile int32_t base_capture, cap_resyncs, dsp_status;
    volatile uint32_t periods_sent, periods_done, late_drops;
    volatile uint32_t out_gain_q16, out_muted;
} ShengAudioControl;

#define SHENG_AUDIO_DIAG_OFFSET 2048u
#define SHENG_AUDIO_DIAG_SLOTS 32u
typedef struct {
    volatile uint32_t count, loads;
    volatile uint32_t selector[SHENG_AUDIO_DIAG_SLOTS], where[SHENG_AUDIO_DIAG_SLOTS];
    volatile uint32_t volume_milli, volume_sets;
    volatile uint32_t mix_peak;
    volatile uint32_t in_misses;
    volatile int32_t ahead_min, ahead_max, behind_min, behind_max;
    volatile uint32_t io_frames, writes;
    volatile uint32_t overlaps, overlap_max;
    volatile uint32_t frames_total, gaps, gap_frames;
    volatile uint32_t interval[6];
    volatile uint64_t last_end, last_host;
    volatile int32_t skew_min, skew_max;
    volatile int32_t io_pri, io_base, io_policy, io_tc, io_pri_min;
    volatile uint32_t io_period, io_computation, io_constraint;
    volatile uint32_t host_clock;
    volatile int32_t host_clock_result;
} ShengAudioDiag;

#define SHENG_AUDIO_TRACE_OFFSET 2560u
#define SHENG_AUDIO_TRACE_SLOTS 128u
typedef struct {
    volatile uint32_t count;
    volatile uint32_t entry[SHENG_AUDIO_TRACE_SLOTS][2];
} ShengAudioTrace;

#endif
